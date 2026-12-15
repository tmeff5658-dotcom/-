/*
  ESP32 Robot Car
  Original project code - customized and maintained by the owner.

  Modes:
  - AUTO: autonomous obstacle avoidance
  - MANUAL: Bluetooth remote control

  Bluetooth device name: STARX_CAR

  IMPORTANT HARDWARE NOTES:
  1. Power the servo from a suitable external 5V supply.
  2. Connect all grounds together (ESP32, motor driver, servo supply).
  3. Do not feed a 5V ultrasonic ECHO signal directly into an ESP32 GPIO.
     Use a voltage divider or logic-level shifter.
  4. Keep USE_REAR_SENSOR false until the rear sensor is physically installed.
*/

#include <ESP32Servo.h>
#include "BluetoothSerial.h"

#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error Bluetooth is not enabled! Enable Bluetooth in the ESP32 board configuration.
#endif

BluetoothSerial SerialBT;
Servo myServo;

// ============================================================
// PIN DEFINITIONS
// ============================================================

// Left motor
#define IN1 15
#define IN2 5
#define ENA 25

// Right motor
#define IN3 18
#define IN4 19
#define ENB 23

// Front ultrasonic sensor (mounted on servo)
#define FRONT_TRIG 27
#define FRONT_ECHO 26

// Rear ultrasonic sensor (optional; not installed yet)
#define REAR_TRIG 12
#define REAR_ECHO 14

// Servo
#define SERVO_PIN 4

// ============================================================
// USER CONFIGURATION
// ============================================================

// Set true for a motor whose physical direction is reversed.
// Change these values instead of swapping motor wires.
const bool LEFT_MOTOR_REVERSED  = false;
const bool RIGHT_MOTOR_REVERSED = false;

// Keep false until the rear ultrasonic sensor is installed and tested.
// Change to true only after connecting and testing the rear sensor.
const bool USE_REAR_SENSOR = false;

// Servo center. Keep at 90 degrees as requested.
// If the sensor does not physically face straight ahead at 90,
// adjust the servo horn mechanically with power disconnected.
const int SERVO_CENTER = 90;
const int SERVO_LEFT   = 150;
const int SERVO_RIGHT  = 30;

// Speed and distance settings
int currentSpeed = 250;                  // 0-255
const int OBSTACLE_DISTANCE = 30;        // cm
const int MAX_DISTANCE = 400;            // cm

// Timing
const int TURN_TIME = 850;               // Calibrate for about 90 degrees
const int SERVO_SETTLE_TIME = 450;
const int REVERSE_TIME = 2000;

// Default mode
bool isAutoMode = true;

// ============================================================
// FUNCTION DECLARATIONS
// ============================================================

int readUltrasonic(int trigPin, int echoPin);
int readRearUltrasonic();
int getAverageDistance(int trigPin, int echoPin);
int getAverageRearDistance();
void scanAndTurnToLongest();
void runAutoObstacleAvoidance();
void checkBluetooth();
void handleBluetoothCommand(char cmd);

void setOneMotor(int inA, int inB, int enablePin,
                 bool forward, bool reversed);
void setDrive(bool leftForward, bool rightForward);
void driveForward();
void driveBackward();
void turnLeft();
void turnRight();
void stopMotors();

// ============================================================
// SETUP
// ============================================================

void setup()
{
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("======================================");
  Serial.println("       ESP32 ROBOT CAR");
  Serial.println("======================================");

  SerialBT.begin("STARX_CAR");
  Serial.println("Bluetooth started: STARX_CAR");

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(ENA, OUTPUT);

  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  pinMode(ENB, OUTPUT);

  pinMode(FRONT_TRIG, OUTPUT);
  pinMode(FRONT_ECHO, INPUT);
  digitalWrite(FRONT_TRIG, LOW);

  // Configure rear pins only when the rear sensor is enabled.
  if (USE_REAR_SENSOR) {
    pinMode(REAR_TRIG, OUTPUT);
    pinMode(REAR_ECHO, INPUT);
    digitalWrite(REAR_TRIG, LOW);
  }

  stopMotors();

  // Servo uses timer 3.
  ESP32PWM::allocateTimer(3);
  myServo.setPeriodHertz(50);
  myServo.attach(SERVO_PIN, 544, 2400);

  // Start centered; no automatic sweep at every power-on.
  myServo.write(SERVO_CENTER);
  delay(700);

  Serial.print("Rear sensor: ");
  Serial.println(USE_REAR_SENSOR ? "ENABLED" : "DISABLED");

  Serial.println("Robot ready - DEFAULT MODE: AUTO");
}

// ============================================================
// MAIN LOOP
// ============================================================

void loop()
{
  checkBluetooth();

  if (isAutoMode) {
    runAutoObstacleAvoidance();
  } else {
    delay(10);
  }
}

// ============================================================
// BLUETOOTH COMMANDS
// ============================================================

void checkBluetooth()
{
  while (SerialBT.available()) {
    char cmd = (char)SerialBT.read();
    handleBluetoothCommand(cmd);
  }
}

void handleBluetoothCommand(char cmd)
{
  Serial.print("Bluetooth command: ");
  Serial.println(cmd);

  switch (cmd) {
    // Manual mode ON
    case 'X':
    case 'W':
      isAutoMode = false;
      stopMotors();
      myServo.write(SERVO_CENTER);
      Serial.println("MODE: MANUAL");
      SerialBT.println("MODE: MANUAL");
      break;

    // Auto mode ON
    case 'x':
    case 'w':
      isAutoMode = true;
      stopMotors();
      myServo.write(SERVO_CENTER);
      Serial.println("MODE: AUTO");
      SerialBT.println("MODE: AUTO");
      break;

    // Manual movement
    case 'F':
      if (!isAutoMode) driveForward();
      break;

    case 'B':
      if (!isAutoMode) driveBackward();
      break;

    case 'L':
      if (!isAutoMode) turnLeft();
      break;

    case 'R':
      if (!isAutoMode) turnRight();
      break;

    case 'S':
    case 'D':
      if (!isAutoMode) stopMotors();
      break;

    // Speed: 0 = slowest setting, 9 = fastest setting
    case '0' ... '9':
      currentSpeed = map(cmd - '0', 0, 9, 100, 255);
      Serial.print("Speed: ");
      Serial.println(currentSpeed);
      break;

    case 'q':
      currentSpeed = 255;
      Serial.println("Speed: MAX");
      break;

    default:
      break;
  }
}

// ============================================================
// MOTOR DIRECTION CONTROL
// ============================================================

// This function applies the per-motor reverse setting.
// No motor wires need to be swapped just to correct direction.
void setOneMotor(int inA, int inB, int enablePin,
                 bool forward, bool reversed)
{
  bool actualForward = forward;

  if (reversed) {
    actualForward = !actualForward;
  }

  digitalWrite(inA, actualForward ? HIGH : LOW);
  digitalWrite(inB, actualForward ? LOW : HIGH);
  analogWrite(enablePin, currentSpeed);
}

// leftForward/rightForward describe the desired movement
// of each side of the robot before applying reverse settings.
void setDrive(bool leftForward, bool rightForward)
{
  setOneMotor(IN1, IN2, ENA, leftForward, LEFT_MOTOR_REVERSED);
  setOneMotor(IN3, IN4, ENB, rightForward, RIGHT_MOTOR_REVERSED);
}

void driveForward()
{
  setDrive(true, true);
}

void driveBackward()
{
  setDrive(false, false);
}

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
  digitalWrite(IN1, LOW);
  digitalWrite(IN2, LOW);
  digitalWrite(IN3, LOW);
  digitalWrite(IN4, LOW);

  analogWrite(ENA, 0);
  analogWrite(ENB, 0);
}

// ============================================================
// AUTONOMOUS OBSTACLE AVOIDANCE
// ============================================================

void runAutoObstacleAvoidance()
{
  int frontDistance = readUltrasonic(FRONT_TRIG, FRONT_ECHO);

  Serial.print("FRONT: ");
  Serial.print(frontDistance);
  Serial.println(" cm");

  // Clear path: continue forward.
  if (frontDistance > OBSTACLE_DISTANCE) {
    driveForward();
    delay(40);
    return;
  }

  // Obstacle ahead: stop and scan both sides.
  Serial.println("FRONT BLOCKED - STOPPING AND SCANNING");
  stopMotors();
  delay(150);

  checkBluetooth();
  if (!isAutoMode) return;

  myServo.write(SERVO_LEFT);
  delay(SERVO_SETTLE_TIME);
  int leftDistance = getAverageDistance(FRONT_TRIG, FRONT_ECHO);

  Serial.print("LEFT: ");
  Serial.print(leftDistance);
  Serial.println(" cm");

  checkBluetooth();
  if (!isAutoMode) {
    myServo.write(SERVO_CENTER);
    return;
  }

  myServo.write(SERVO_RIGHT);
  delay(SERVO_SETTLE_TIME);
  int rightDistance = getAverageDistance(FRONT_TRIG, FRONT_ECHO);

  Serial.print("RIGHT: ");
  Serial.print(rightDistance);
  Serial.println(" cm");

  myServo.write(SERVO_CENTER);
  delay(250);

  checkBluetooth();
  if (!isAutoMode) return;

  bool frontBlocked = (frontDistance <= OBSTACLE_DISTANCE);
  bool leftBlocked  = (leftDistance <= OBSTACLE_DISTANCE);
  bool rightBlocked = (rightDistance <= OBSTACLE_DISTANCE);

  // All three forward directions blocked.
  if (frontBlocked && leftBlocked && rightBlocked) {

    // Rear sensor is used only when explicitly enabled.
    if (!USE_REAR_SENSOR) {
      Serial.println("FRONT/LEFT/RIGHT BLOCKED - REAR SENSOR DISABLED");
      Serial.println("Stopping safely; no reverse movement.");
      stopMotors();
      delay(400);
      return;
    }

    int rearDistance = getAverageRearDistance();

    Serial.print("REAR: ");
    Serial.print(rearDistance);
    Serial.println(" cm");

    // Reverse only if the installed rear sensor reports clear space.
    if (rearDistance > OBSTACLE_DISTANCE) {
      Serial.println("Rear is clear - reversing with active rear monitoring.");
      driveBackward();

      unsigned long startReverseTime = millis();

      while (millis() - startReverseTime < (unsigned long)REVERSE_TIME) {
        checkBluetooth();

        if (!isAutoMode) {
          stopMotors();
          return;
        }

        int currentRearDistance = readRearUltrasonic();

        // Fail-safe: stop for a nearby obstacle OR missing/invalid echo.
        if (currentRearDistance < 0 ||
            currentRearDistance <= OBSTACLE_DISTANCE) {
          Serial.println("Rear obstacle detected - STOP");
          stopMotors();
          break;
        }

        delay(40);
      }

      stopMotors();
      delay(150);
      scanAndTurnToLongest();
      return;
    } else {
      Serial.println("Rear blocked - staying stopped.");
      stopMotors();
      delay(400);
      return;
    }
  }

  // Choose the side with the greater measured distance.
  if (leftDistance > rightDistance) {
    Serial.println("Turning LEFT - more space.");
    turnLeft();
    delay(TURN_TIME);
  } else {
    Serial.println("Turning RIGHT - more space.");
    turnRight();
    delay(TURN_TIME);
  }

  stopMotors();
  delay(100);
}

// ============================================================
// RESCAN AFTER REVERSING
// ============================================================

void scanAndTurnToLongest()
{
  stopMotors();
  delay(150);

  checkBluetooth();
  if (!isAutoMode) return;

  myServo.write(SERVO_LEFT);
  delay(SERVO_SETTLE_TIME);
  int leftDistance = getAverageDistance(FRONT_TRIG, FRONT_ECHO);

  checkBluetooth();
  if (!isAutoMode) {
    myServo.write(SERVO_CENTER);
    return;
  }

  myServo.write(SERVO_RIGHT);
  delay(SERVO_SETTLE_TIME);
  int rightDistance = getAverageDistance(FRONT_TRIG, FRONT_ECHO);

  myServo.write(SERVO_CENTER);
  delay(250);

  checkBluetooth();
  if (!isAutoMode) return;

  if (leftDistance > rightDistance) {
    Serial.println("Rescan: turning LEFT.");
    turnLeft();
  } else {
    Serial.println("Rescan: turning RIGHT.");
    turnRight();
  }

  delay(TURN_TIME);
  stopMotors();
  delay(100);
}

// ============================================================
// ULTRASONIC SENSOR FUNCTIONS
// ============================================================

int readUltrasonic(int trigPin, int echoPin)
{
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);

  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);

  digitalWrite(trigPin, LOW);

  unsigned long duration = pulseIn(echoPin, HIGH, 24000);

  // In the main navigation logic, no echo is treated as open range.
  // For the rear sensor, this is safe only if the sensor is installed
  // and its wiring has already been tested.
  if (duration == 0) {
    return MAX_DISTANCE;
  }

  int distance = duration / 58;

  if (distance <= 0) {
    return MAX_DISTANCE;
  }

  return min(distance, MAX_DISTANCE);
}

int readRearUltrasonic()
{
  digitalWrite(REAR_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(REAR_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(REAR_TRIG, LOW);

  unsigned long duration = pulseIn(REAR_ECHO, HIGH, 24000);

  // A missing echo is NOT treated as free space for reverse driving.
  if (duration == 0) return -1;

  int distance = duration / 58;
  if (distance <= 0) return -1;

  return min(distance, MAX_DISTANCE);
}

int getAverageDistance(int trigPin, int echoPin)
{
  const int SAMPLES = 3;
  long total = 0;

  for (int i = 0; i < SAMPLES; i++) {
    total += readUltrasonic(trigPin, echoPin);
    delay(30);
  }

  return total / SAMPLES;
}

int getAverageRearDistance()
{
  const int SAMPLES = 3;
  long total = 0;

  for (int i = 0; i < SAMPLES; i++) {
    int distance = readRearUltrasonic();

    // Any failed sample makes the rear reading invalid.
    if (distance < 0) return -1;

    total += distance;
    delay(30);
  }

  return total / SAMPLES;
}
