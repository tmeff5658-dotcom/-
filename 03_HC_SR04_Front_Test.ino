/*
  COMPONENT TEST - FRONT HC-SR04
  Pin map from the currently supplied car sketch.
  TRIG = GPIO27; ECHO = GPIO26

  IMPORTANT: If this HC-SR04 module's ECHO is 5V, use a voltage divider
  or level shifter so the ESP32 GPIO receives no more than 3.3V.
  Keep the sensor still and place a flat object in front of it.
*/

#define TRIG_PIN 27
#define ECHO_PIN 26

float readDistanceCm()
{
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 25000UL);
  if (duration == 0) return -1.0f;
  return (float)duration * 0.0343f / 2.0f;
}

void setup()
{
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  digitalWrite(TRIG_PIN, LOW);
  Serial.println("FRONT HC-SR04 test started. Open Serial Monitor at 115200.");
}

void loop()
{
  float cm = readDistanceCm();
  if (cm < 0) {
    Serial.println("NO ECHO - check VCC, GND, TRIG, ECHO and level shifter.");
  } else {
    Serial.print("Distance: ");
    Serial.print(cm, 1);
    Serial.println(" cm");
  }
  delay(300);
}
