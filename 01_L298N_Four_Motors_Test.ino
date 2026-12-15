/*
  COMPONENT TEST 01 - L298N + FOUR DC MOTORS
  Pin map copied from the currently supplied robot-car sketch.

  Left pair : IN1=15, IN2=5,  ENA=25
  Right pair: IN3=18, IN4=19, ENB=23

  IMPORTANT:
  - Lift the robot so all four wheels are clear of the floor.
  - Use a suitable motor battery/supply for the motors and L298N.
  - ESP32 GND and L298N GND must be common.
  - Remove the ENA/ENB jumpers if you are driving ENA/ENB from GPIO PWM.
  - This tests each SIDE as a pair. To identify one bad motor in a pair,
    unplug the other motor from that output pair and repeat.
*/

#define LEFT_IN1  15
#define LEFT_IN2  5
#define LEFT_EN   25

#define RIGHT_IN1 18
#define RIGHT_IN2 19
#define RIGHT_EN  23

// Change only if a side physically spins opposite to the expected direction.
const bool LEFT_MOTOR_REVERSED  = false;
const bool RIGHT_MOTOR_REVERSED = false;

const int TEST_SPEED = 110;  // deliberately slow for first test (0..255)

void setSide(int inA, int inB, int en, bool forward, bool reversed)
{
  bool actualForward = reversed ? !forward : forward;
  digitalWrite(inA, actualForward ? HIGH : LOW);
  digitalWrite(inB, actualForward ? LOW : HIGH);
  analogWrite(en, TEST_SPEED);
}

void stopAll()
{
  digitalWrite(LEFT_IN1, LOW);
  digitalWrite(LEFT_IN2, LOW);
  digitalWrite(RIGHT_IN1, LOW);
  digitalWrite(RIGHT_IN2, LOW);
  analogWrite(LEFT_EN, 0);
  analogWrite(RIGHT_EN, 0);
}

void runMotion(bool leftForward, bool rightForward, unsigned long durationMs)
{
  setSide(LEFT_IN1, LEFT_IN2, LEFT_EN, leftForward, LEFT_MOTOR_REVERSED);
  setSide(RIGHT_IN1, RIGHT_IN2, RIGHT_EN, rightForward, RIGHT_MOTOR_REVERSED);
  delay(durationMs);
  stopAll();
  delay(1200);
}

void setup()
{
  Serial.begin(115200);
  pinMode(LEFT_IN1, OUTPUT);
  pinMode(LEFT_IN2, OUTPUT);
  pinMode(LEFT_EN, OUTPUT);
  pinMode(RIGHT_IN1, OUTPUT);
  pinMode(RIGHT_IN2, OUTPUT);
  pinMode(RIGHT_EN, OUTPUT);
  stopAll();

  Serial.println("L298N FOUR-MOTOR TEST");
  Serial.println("Wheels must be lifted. Starting in 3 seconds...");
  delay(3000);

  Serial.println("TEST 1: FORWARD");
  runMotion(true, true, 1200);

  Serial.println("TEST 2: BACKWARD");
  runMotion(false, false, 1200);

  Serial.println("TEST 3: TURN LEFT (left side backward, right side forward)");
  runMotion(false, true, 900);

  Serial.println("TEST 4: TURN RIGHT (left side forward, right side backward)");
  runMotion(true, false, 900);

  stopAll();
  Serial.println("Motor test sequence finished. Motors are stopped.");
}

void loop()
{
  // No repeated movement. Reset the ESP32 to run the test again.
  stopAll();
  delay(100);
}
