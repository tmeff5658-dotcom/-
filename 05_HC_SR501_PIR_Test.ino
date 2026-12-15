/*
  COMPONENT TEST 05 - HC-SR501 PIR MOTION SENSOR
  OUT pin from the saved STARK sensor-test source: GPIO23.
  Power the module according to its board marking (many HC-SR501 boards use 5V).
  Allow its startup calibration time before evaluating the output.
*/

#define PIR_PIN 23

int previousState = -1;

void setup()
{
  Serial.begin(115200);
  pinMode(PIR_PIN, INPUT);
  Serial.println("HC-SR501 test started.");
  Serial.println("Wait 30-60 seconds for PIR warm-up/calibration.");
}

void loop()
{
  int state = digitalRead(PIR_PIN);
  if (state != previousState) {
    previousState = state;
    if (state == HIGH) Serial.println("MOTION DETECTED (OUT=HIGH)");
    else Serial.println("No motion (OUT=LOW)");
  }
  delay(50);
}
