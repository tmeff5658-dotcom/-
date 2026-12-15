/*
  COMPONENT TEST 06 - INMP441 DIGITAL MICROPHONE
  Uses the I2S pin map from the saved STARK source:
  SD=GPIO32, SCK/BCLK=GPIO33, WS/LRCLK=GPIO25.

  INMP441: VDD -> 3V3 (not 5V), GND -> GND, L/R -> GND for LEFT channel.
  Target Arduino-ESP32 core: 3.x with ESP_I2S.h (same API as the saved project).
*/

#include <ESP_I2S.h>
#include <math.h>

#define MIC_SD   32
#define MIC_SCK  33
#define MIC_WS   25
#define SAMPLE_RATE 16000

I2SClass mic;
bool micReady = false;
int16_t samples[256];

void setup()
{
  Serial.begin(115200);
  delay(300);
  mic.setPins(MIC_SCK, MIC_WS, -1, MIC_SD, -1);

  micReady = mic.begin(I2S_MODE_STD, SAMPLE_RATE,
                       I2S_DATA_BIT_WIDTH_32BIT,
                       I2S_SLOT_MODE_MONO);
  if (micReady) {
    micReady = mic.configureRX(SAMPLE_RATE,
                               I2S_DATA_BIT_WIDTH_32BIT,
                               I2S_SLOT_MODE_MONO,
                               I2S_RX_TRANSFORM_32_TO_16);
  }

  Serial.printf("INMP441 SD=%d SCK=%d WS=%d -> %s\n",
                MIC_SD, MIC_SCK, MIC_WS,
                micReady ? "READY" : "I2S INIT FAILED");
  Serial.println("Speak, clap softly, or rub fingers near the microphone.");
}

void loop()
{
  if (!micReady) {
    delay(1000);
    return;
  }

  size_t bytesRead = mic.readBytes((char *)samples, sizeof(samples));
  if (bytesRead < sizeof(int16_t)) return;

  size_t count = bytesRead / sizeof(int16_t);
  uint64_t sumSquares = 0;
  uint16_t peak = 0;

  for (size_t i = 0; i < count; i++) {
    int32_t v = samples[i];
    uint16_t magnitude = (uint16_t)(v < 0 ? -v : v);
    if (magnitude > peak) peak = magnitude;
    sumSquares += (uint64_t)((int64_t)v * (int64_t)v);
  }

  float rms = sqrtf((float)sumSquares / (float)count);
  Serial.printf("MIC OK | peak=%u | RMS=%.1f\n", peak, rms);
}
