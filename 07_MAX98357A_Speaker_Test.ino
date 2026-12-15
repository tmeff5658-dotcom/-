/*
  COMPONENT TEST 07 - MAX98357A + SPEAKER
  Uses the saved STARK pin map: BCLK=GPIO26, LRC/WS=GPIO27, DIN=GPIO14.

  MAX98357A VIN -> suitable 5V supply, GND -> common GND.
  Speaker connects only between the amplifier's SPK+ and SPK- terminals.
  The speaker output is bridged: NEVER connect SPK- to GND.
  Begin with the speaker at low volume / suitable power rating.
*/

#include <ESP_I2S.h>

#define SPK_BCLK 26
#define SPK_LRC  27
#define SPK_DIN  14
#define SPK_RATE 24000

I2SClass speaker;
bool speakerReady = false;

void playTone(uint16_t frequency, uint16_t durationMs)
{
  const uint32_t totalFrames = (uint32_t)SPK_RATE * durationMs / 1000UL;
  const float step = 2.0f * PI * frequency / SPK_RATE;
  float phase = 0.0f;
  int16_t buffer[256];
  uint32_t sent = 0;

  while (sent < totalFrames) {
    int frames = 0;
    while (frames < 128 && sent < totalFrames) {
      int16_t value = (int16_t)(sinf(phase) * 2500.0f); // low initial amplitude
      buffer[frames * 2] = value;
      buffer[frames * 2 + 1] = value;
      phase += step;
      if (phase >= 2.0f * PI) phase -= 2.0f * PI;
      frames++;
      sent++;
    }
    speaker.write((uint8_t *)buffer, frames * 2 * sizeof(int16_t));
  }
}

void setup()
{
  Serial.begin(115200);
  delay(300);
  speaker.setPins(SPK_BCLK, SPK_LRC, SPK_DIN, -1, -1);
  speakerReady = speaker.begin(I2S_MODE_STD, SPK_RATE,
                               I2S_DATA_BIT_WIDTH_16BIT,
                               I2S_SLOT_MODE_STEREO);

  Serial.printf("MAX98357A BCLK=%d LRC=%d DIN=%d -> %s\n",
                SPK_BCLK, SPK_LRC, SPK_DIN,
                speakerReady ? "READY" : "I2S INIT FAILED");
  if (speakerReady) {
    Serial.println("Playing three quiet test tones.");
    delay(500);
    playTone(440, 350);
    delay(250);
    playTone(660, 350);
    delay(250);
    playTone(880, 350);
    Serial.println("Speaker test finished.");
  }
}

void loop()
{
  delay(1000);
}
