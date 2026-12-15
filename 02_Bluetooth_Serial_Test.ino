/*
  COMPONENT TEST 02 - CLASSIC BLUETOOTH SERIAL
  Target: original ESP32 / ESP32-WROOM-32 with Bluetooth Classic.
  Bluetooth name: STARX_CAR

  Pair/connect using the Android Arduino Bluetooth Controller app.
  Any received character is shown in Serial Monitor and echoed to the phone.
  This sketch does not move the motors.
*/

#include "BluetoothSerial.h"

#if !defined(CONFIG_BT_ENABLED) || !defined(CONFIG_BLUEDROID_ENABLED)
#error Bluetooth Classic is not enabled/available for this ESP32 target.
#endif

BluetoothSerial SerialBT;

void setup()
{
  Serial.begin(115200);
  delay(300);
  SerialBT.begin("STARX_CAR");
  Serial.println("Bluetooth test ready.");
  Serial.println("Pair with STARX_CAR, connect in the app, then press any button.");
  SerialBT.println("STARX_CAR: Bluetooth test connected.");
}

void loop()
{
  while (SerialBT.available()) {
    char c = (char)SerialBT.read();
    Serial.print("Received: '");
    Serial.print(c);
    Serial.print("'  HEX=0x");
    Serial.println((uint8_t)c, HEX);
    SerialBT.print("ESP32 received: ");
    SerialBT.println(c);
  }

  while (Serial.available()) {
    SerialBT.write(Serial.read());
  }
  delay(5);
}
