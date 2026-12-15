/*
  STARX_CAR - ESP32 Robot Car Movement Firmware
  Project-specific customized version.

  Based on a reference obstacle-avoidance / Bluetooth RC sketch and adapted
  for this build: four DC motors driven by one L298N, one front ultrasonic
  sensor mounted on a servo, and an optional rear ultrasonic sensor.

  Bluetooth name: STARX_CAR

  IMPORTANT:
  - This sketch uses the movement pin map listed below.
  - L298N ENA and ENB jumpers must be REMOVED to use PWM speed control.
  - Both motors on each side are connected to that L298N channel in parallel.
    Confirm their combined stall current is within the driver's safe rating.
  - Join ESP32, L298N, sensor and servo-supply grounds.
  - Do not connect a 5 V HC-SR04 ECHO directly to an ESP32 GPIO. Use a
    voltage divider or level shifter.
  - Rear sensor support is disabled until the sensor is installed and tested.
  - If this same ESP32 also has the STARK OLED/audio wiring, see the pin-conflict
    warning in the accompanying notes before powering everything together.
*/

#include <ESP32Servo.h>
#include "BluetoothSerial.h"

#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error Bluetooth Classic is not enabled for this ESP32 board configuration.
#endif

BluetoothSerial SerialBT;
Servo distanceServo;

// ============================================================
// 1. PIN MAP - MOVEMENT HARDWARE
// ============================================================

// L298N channel A: both LEFT motors
#define LEFT_IN1   15
#define LEFT_IN2    5
#define LEFT_EN     25

// L298N channel B: both RIGHT motors
#define RIGHT_IN1  18
#define RIGHT_IN2  19
#define RIGHT_EN   23

// Front HC-SR04 (mounted on the servo)
#define FRONT_TRIG 27
#define FRONT_ECHO 26

// Rear HC-SR04 (optional; leave disconnected while disabled)
#define REAR_TRIG  12
#define REAR_ECHO  14

// Servo signal
#define DISTANCE_SERVO_PIN 4

// ============================================================
// 2. SETTINGS TO ADJUST FOR THIS ROBOT
// ============================================================

// Set true if that side moves opposite to the requested direction.
// Try one side at a time during the first motor test.
const bool LEFT_SIDE_REVERSED  = false;
const bool RIGHT_SIDE_REVERSED = false;

// Keep false until the rear sensor is physically installed and verified.
const bool USE_REAR_SENSOR = false;

// Arduino Bluetooth Controller command mapping.
// Expected app commands: F, B, L, R, S; Dimmer sends decimal 0..255;
// q = max speed. Light-button ON sends 'X' (AUTO), OFF sends 'x' (MANUAL).
const char AUTO_MODE_COMMAND   = 'X';
const char MANUAL_MODE_COMMAND = 'x';

// Servo angles. 90 degrees is straight ahead.
const int SERVO_CENTER = 90;
const int SERVO_LEFT   = 150;
const int SERVO_RIGHT  = 30;

// Movement limits
int currentSpeed = 150;                 // Initial PWM: 0..255
const int MAX_DRIVE_PWM = 255;

// Numeric buffer for the app Dimmer. It accepts decimal values 0..255,
// terminated by CR/LF or by a short pause between Bluetooth packets.
char btNumberBuffer[4] = {0};
uint8_t btNumberLength = 0;
unsigned long btLastNumberByteAt = 0;
const unsigned long BT_NUMBER_GAP_MS = 80;
const int OBSTACLE_DISTANCE_CM = 30;
const int MAX_DISTANCE_CM = 400;

// Timing - TURN_TIME must be calibrated on the real robot.
const unsigned long TURN_TIME_MS = 850;
const unsigned long SERVO_SETTLE_MS = 450;
const unsigned long REVERSE_TIME_MS = 2000;
const unsigned long SENSOR_RETRY_MS = 120;

// Start in MANUAL mode so the car does not drive away immediately at power-on.
bool isAutoMode = false;

// Remember the current drive request so a speed-slider change updates PWM
// immediately without requiring another direction command.
bool motorsRunning = false;
bool leftSideForward = true;
bool rightSideForward = true;

// ============================================================
// 3. FUNCTION DECLARATIONS
// ============================================================

void checkBluetooth();
void handleBluetoothCommand(char command);
void setMode(bool autoMode);
void setSpeedFromValue(int value);
void flushBluetoothNumber();

void applyMotorOutputs();
void setDrive(bool leftForward, bool rightForward);
void driveForward();
void driveBackward();
void turnLeft();
void turnRight();
void stopMotors();

int readDistanceCM(int trigPin, int echoPin);
int readAverageDistanceCM(int trigPin, int echoPin);
bool waitWhileAuto(unsigned long durationMs);
int scanAtAngle(int angle, const char *label);
void runAutoObstacleAvoidance();
void scanAndTurnToLongest();
void turnForAuto(unsigned long durationMs, bool turnLeftDirection);

// ============================================================
// 4. SETUP
// ============================================================

void setup()
{
  Serial.begin(115200);
  delay(400);

  Serial.println();
  Serial.println("========================================");
  Serial.println(" STARX_CAR - MOVEMENT FIRMWARE");
  Serial.println("========================================");

  // Motor pins
  pinMode(LEFT_IN1, OUTPUT);
  pinMode(LEFT_IN2, OUTPUT);
  pinMode(LEFT_EN, OUTPUT);
  pinMode(RIGHT_IN1, OUTPUT);
  pinMode(RIGHT_IN2, OUTPUT);
  pinMode(RIGHT_EN, OUTPUT);
  stopMotors();

  // Front distance sensor
  pinMode(FRONT_TRIG, OUTPUT);
  pinMode(FRONT_ECHO, INPUT);
  digitalWrite(FRONT_TRIG, LOW);

  // Configure rear pins only after enabling and installing that sensor.
  if (USE_REAR_SENSOR) {
    pinMode(REAR_TRIG, OUTPUT);
    pinMode(REAR_ECHO, INPUT);
    digitalWrite(REAR_TRIG, LOW);
  }

  // Servo is initialized at the center. No startup sweep is performed.
  ESP32PWM::allocateTimer(3);
  distanceServo.setPeriodHertz(50);
  distanceServo.attach(DISTANCE_SERVO_PIN, 544, 2400);
  distanceServo.write(SERVO_CENTER);
  delay(500);

  // Bluetooth Classic (works with the original ESP32-WROOM-32).
  SerialBT.begin("STARX_CAR");

  Serial.println("Bluetooth device: STARX_CAR");
  Serial.println("Initial mode: MANUAL (motors stopped)");
  Serial.printf("Rear sensor: %s\n", USE_REAR_SENSOR ? "ENABLED" : "DISABLED");
  Serial.printf("Initial speed PWM: %d\n", currentSpeed);
  Serial.println("Light ON command X = AUTO; Light OFF command x = MANUAL");
}

// ============================================================
// 5. MAIN LOOP
// ============================================================

void loop()
{
  checkBluetooth();

  if (isAutoMode) {
    runAutoObstacleAvoidance();
  } else {
    delay(5);
  }
}

// ============================================================
// 6. BLUETOOTH CONTROL
// ============================================================

void checkBluetooth()
{
  while (SerialBT.available() > 0) {
    char command = (char)SerialBT.read();

    // The Dimmer may send a number such as "175" rather than one letter.
    if (command >= '0' && command <= '9') {
      if (btNumberLength < 3) {
        btNumberBuffer[btNumberLength++] = command;
        btNumberBuffer[btNumberLength] = '\0';
      } else {
        // More than three digits cannot be a valid 0..255 speed value.
        btNumberLength = 0;
        btNumberBuffer[0] = '\0';
      }
      btLastNumberByteAt = millis();
      continue;
    }

    // A line ending explicitly finishes the numeric Dimmer value.
    if (command == '\r' || command == '\n') {
      flushBluetoothNumber();
      continue;
    }

    if (command == ' ' || command == '\t') continue;

    // A letter command finishes any number received immediately before it.
    flushBluetoothNumber();
    Serial.print("BT received: ");
    Serial.println(command);
    handleBluetoothCommand(command);
  }

  // Some Dimmer configurations send the number without a line ending.
  if (btNumberLength > 0 && millis() - btLastNumberByteAt >= BT_NUMBER_GAP_MS) {
    flushBluetoothNumber();
  }
}

void flushBluetoothNumber()
{
  if (btNumberLength == 0) return;

  int value = atoi(btNumberBuffer);
  btNumberLength = 0;
  btNumberBuffer[0] = '\0';
  setSpeedFromValue(value);
}

void setMode(bool autoMode)
{
  isAutoMode = autoMode;
  stopMotors();
  distanceServo.write(SERVO_CENTER);

  if (isAutoMode) {
    Serial.println("MODE: AUTO");
    SerialBT.println("MODE: AUTO");
  } else {
    Serial.println("MODE: MANUAL");
    SerialBT.println("MODE: MANUAL");
  }
}

void setSpeedFromValue(int value)
{
  currentSpeed = constrain(value, 0, MAX_DRIVE_PWM);

  // Re-apply the current direction immediately if the motors are moving.
  if (motorsRunning) applyMotorOutputs();

  Serial.printf("Dimmer value -> PWM %d\n", currentSpeed);
  SerialBT.print("SPEED: ");
  SerialBT.println(currentSpeed);
}

void handleBluetoothCommand(char command)
{
  if (command == AUTO_MODE_COMMAND || command == 'W') {
    setMode(true);
    return;
  }

  if (command == MANUAL_MODE_COMMAND || command == 'w') {
    setMode(false);
    return;
  }

  // Emergency stop always works, including while AUTO mode is active.
  if (command == 'S' || command == 'D') {
    setMode(false);
    return;
  }

  // The numeric Dimmer value is handled in checkBluetooth().
  if (command == 'q') {
    currentSpeed = MAX_DRIVE_PWM;
    if (motorsRunning) applyMotorOutputs();
    Serial.println("Speed: MAX");
    SerialBT.println("SPEED: MAX");
    return;
  }

  // Direction commands are accepted only in MANUAL mode.
  if (isAutoMode) return;

  switch (command) {
    case 'F': driveForward();  break;
    case 'B': driveBackward(); break;
    case 'L': turnLeft();      break;
    case 'R': turnRight();     break;
    default: break;
  }
}

// ============================================================
// 7. MOTOR CONTROL - TWO L298N CHANNELS / FOUR DC MOTORS
// ============================================================

void applyMotorOutputs()
{
  bool actualLeftForward = leftSideForward;
  bool actualRightForward = rightSideForward;

  if (LEFT_SIDE_REVERSED)  actualLeftForward = !actualLeftForward;
  if (RIGHT_SIDE_REVERSED) actualRightForward = !actualRightForward;

  digitalWrite(LEFT_IN1, actualLeftForward ? HIGH : LOW);
  digitalWrite(LEFT_IN2, actualLeftForward ? LOW : HIGH);
  digitalWrite(RIGHT_IN1, actualRightForward ? HIGH : LOW);
  digitalWrite(RIGHT_IN2, actualRightForward ? LOW : HIGH);

  analogWrite(LEFT_EN, currentSpeed);
  analogWrite(RIGHT_EN, currentSpeed);
}

void setDrive(bool leftForward, bool rightForward)
{
  leftSideForward = leftForward;
  rightSideForward = rightForward;
  motorsRunning = true;
  applyMotorOutputs();
}

void driveForward()
{
  setDrive(true, true);
}

void driveBackward()
{
  setDrive(false, false);
}

// Differential steering: left side forward, right side backward.
void turnLeft()
{
  setDrive(true, false);
}

void turnRight()
{
  setDrive(false, true);
}

void stopMotors()
{
  motorsRunning = false;

  digitalWrite(LEFT_IN1, LOW);
  digitalWrite(LEFT_IN2, LOW);
  digitalWrite(RIGHT_IN1, LOW);
  digitalWrite(RIGHT_IN2, LOW);

  analogWrite(LEFT_EN, 0);
  analogWrite(RIGHT_EN, 0);
}

// ============================================================
// 8. ULTRASONIC SENSOR - SAFE READINGS
// ============================================================

// Returns -1 when no valid echo is received. A missing reading is not
// interpreted as a clear path.
int readDistanceCM(int trigPin, int echoPin)
{
  digitalWrite(trigPin, LOW);
  delayMicroseconds(3);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  unsigned long duration = pulseIn(echoPin, HIGH, 25000UL);
  if (duration == 0) return -1;

  int distance = (int)(duration / 58UL);
  if (distance <= 0) return -1;
  if (distance > MAX_DISTANCE_CM) distance = MAX_DISTANCE_CM;

  return distance;
}

// Average the valid samples. At least two of three readings must be valid.
int readAverageDistanceCM(int trigPin, int echoPin)
{
  const int SAMPLE_COUNT = 3;
  long total = 0;
  int validSamples = 0;

  for (int i = 0; i < SAMPLE_COUNT; i++) {
    int reading = readDistanceCM(trigPin, echoPin);
    if (reading >= 0) {
      total += reading;
      validSamples++;
    }
    delay(25);
  }

  if (validSamples < 2) return -1;
  return (int)(total / validSamples);
}

// ============================================================
// 9. NON-BLOCKING-STYLE WAITS - KEEP BLUETOOTH RESPONSIVE
// ============================================================

bool waitWhileAuto(unsigned long durationMs)
{
  unsigned long startedAt = millis();

  while (millis() - startedAt < durationMs) {
    checkBluetooth();
    if (!isAutoMode) return false;
    delay(5);
  }

  return isAutoMode;
}

int scanAtAngle(int angle, const char *label)
{
  distanceServo.write(angle);
  if (!waitWhileAuto(SERVO_SETTLE_MS)) {
    distanceServo.write(SERVO_CENTER);
    return -1;
  }

  int distance = readAverageDistanceCM(FRONT_TRIG, FRONT_ECHO);
  Serial.printf("%s: ", label);
  if (distance < 0) Serial.println("NO VALID ECHO");
  else Serial.printf("%d cm\n", distance);

  return distance;
}

void turnForAuto(unsigned long durationMs, bool turnLeftDirection)
{
  if (!isAutoMode) return;

  if (turnLeftDirection) turnLeft();
  else turnRight();

  unsigned long startedAt = millis();
  while (millis() - startedAt < durationMs) {
    checkBluetooth();
    if (!isAutoMode) {
      stopMotors();
      return;
    }
    delay(5);
  }

  stopMotors();
}

// ============================================================
// 10. AUTONOMOUS OBSTACLE AVOIDANCE
// ============================================================

void runAutoObstacleAvoidance()
{
  int frontDistance = readAverageDistanceCM(FRONT_TRIG, FRONT_ECHO);

  if (frontDistance < 0) {
    stopMotors();
    Serial.println("FRONT SENSOR: no valid reading - staying stopped.");
    delay(SENSOR_RETRY_MS);
    return;
  }

  Serial.printf("FRONT: %d cm\n", frontDistance);

  // Front path is clear.
  if (frontDistance > OBSTACLE_DISTANCE_CM) {
    driveForward();
    delay(40);
    return;
  }

  // Obstacle ahead: stop, then scan left and right.
  stopMotors();
  Serial.println("Front blocked - scanning left and right.");
  if (!waitWhileAuto(150)) return;

  int leftDistance = scanAtAngle(SERVO_LEFT, "LEFT");
  if (!isAutoMode) return;

  int rightDistance = scanAtAngle(SERVO_RIGHT, "RIGHT");
  if (!isAutoMode) return;

  distanceServo.write(SERVO_CENTER);
  if (!waitWhileAuto(200)) return;

  bool frontBlocked = (frontDistance <= OBSTACLE_DISTANCE_CM);
  bool leftBlocked  = (leftDistance >= 0 && leftDistance <= OBSTACLE_DISTANCE_CM);
  bool rightBlocked = (rightDistance >= 0 && rightDistance <= OBSTACLE_DISTANCE_CM);

  // If both side readings are invalid, do not guess which way is safe.
  if (leftDistance < 0 && rightDistance < 0) {
    stopMotors();
    Serial.println("Both side readings invalid - staying stopped.");
    delay(SENSOR_RETRY_MS);
    return;
  }

  // All three front directions are confirmed blocked.
  if (frontBlocked && leftBlocked && rightBlocked) {
    if (!USE_REAR_SENSOR) {
      stopMotors();
      Serial.println("Front, left and right blocked. Rear sensor disabled - no reverse.");
      delay(400);
      return;
    }

    int rearDistance = readAverageDistanceCM(REAR_TRIG, REAR_ECHO);
    if (rearDistance < 0 || rearDistance <= OBSTACLE_DISTANCE_CM) {
      stopMotors();
      Serial.println("Rear not confirmed clear - staying stopped.");
      delay(400);
      return;
    }

    Serial.printf("REAR: %d cm - reversing with rear monitoring.\n", rearDistance);
    driveBackward();
    unsigned long reverseStartedAt = millis();

    while (millis() - reverseStartedAt < REVERSE_TIME_MS) {
      checkBluetooth();
      if (!isAutoMode) {
        stopMotors();
        return;
      }

      int currentRearDistance = readDistanceCM(REAR_TRIG, REAR_ECHO);
      if (currentRearDistance < 0 || currentRearDistance <= OBSTACLE_DISTANCE_CM) {
        stopMotors();
        Serial.println("Rear obstacle / invalid reading - stopped immediately.");
        break;
      }

      delay(40);
    }

    stopMotors();
    if (!waitWhileAuto(150)) return;
    scanAndTurnToLongest();
    return;
  }

  // One side may be selected only if it has a valid reading and enough space.
  bool leftIsUsable  = (leftDistance > OBSTACLE_DISTANCE_CM);
  bool rightIsUsable = (rightDistance > OBSTACLE_DISTANCE_CM);

  if (!leftIsUsable && !rightIsUsable) {
    stopMotors();
    Serial.println("No side has a confirmed clear path - staying stopped.");
    delay(SENSOR_RETRY_MS);
    return;
  }

  bool chooseLeft;
  if (leftIsUsable && !rightIsUsable) chooseLeft = true;
  else if (!leftIsUsable && rightIsUsable) chooseLeft = false;
  else chooseLeft = (leftDistance > rightDistance);

  Serial.println(chooseLeft ? "Turning LEFT toward the clearer side." :
                              "Turning RIGHT toward the clearer side.");
  turnForAuto(TURN_TIME_MS, chooseLeft);
  if (!isAutoMode) return;
  waitWhileAuto(100);
}

// ============================================================
// 11. RE-SCAN AFTER REVERSE
// ============================================================

void scanAndTurnToLongest()
{
  if (!isAutoMode) return;

  int leftDistance = scanAtAngle(SERVO_LEFT, "RESCAN LEFT");
  if (!isAutoMode) return;

  int rightDistance = scanAtAngle(SERVO_RIGHT, "RESCAN RIGHT");
  if (!isAutoMode) return;

  distanceServo.write(SERVO_CENTER);
  if (!waitWhileAuto(200)) return;

  bool leftIsUsable = (leftDistance > OBSTACLE_DISTANCE_CM);
  bool rightIsUsable = (rightDistance > OBSTACLE_DISTANCE_CM);

  if (!leftIsUsable && !rightIsUsable) {
    stopMotors();
    Serial.println("No confirmed clear direction after reverse - staying stopped.");
    return;
  }

  bool chooseLeft;
  if (leftIsUsable && !rightIsUsable) chooseLeft = true;
  else if (!leftIsUsable && rightIsUsable) chooseLeft = false;
  else chooseLeft = (leftDistance > rightDistance);

  turnForAuto(TURN_TIME_MS, chooseLeft);
}
