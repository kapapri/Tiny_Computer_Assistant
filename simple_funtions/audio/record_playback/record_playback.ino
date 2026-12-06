#include <Arduino.h>
#include "ESP_I2S.h"

#define SAMPLE_RATE 16000
#define REC_TIME    5   // seconds

// Onboard PDM mic (XIAO ESP32-S3 Sense)
#define MIC_CLK  42
#define MIC_DATA 41

// MAX98357 amp
#define I2S_BCLK 7
#define I2S_LRC  4
#define I2S_DOUT 2

I2SClass i2s;   // microphone
I2SClass i2s1;  // speaker

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.printf("PSRAM size: %u bytes\n", (unsigned)ESP.getPsramSize());

  i2s.setPinsPdmRx(MIC_CLK, MIC_DATA);
  if (!i2s.begin(I2S_MODE_PDM_RX, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    Serial.println("Failed to initialize I2S PDM RX");
    while (1) delay(1000);
  }

  i2s1.setPins(I2S_BCLK, I2S_LRC, I2S_DOUT);
  if (!i2s1.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    Serial.println("MAX98357 initialization failed!");
    while (1) delay(1000);
  }
}

void loop() {
  size_t wav_size = 0;

  Serial.println("start REC - speak now");
  uint8_t *wav_buffer = i2s.recordWAV(REC_TIME, &wav_size);
  if (wav_buffer == NULL || wav_size <= 44) {
    Serial.println("Recording failed (check PSRAM setting)");
    delay(3000);
    return;
  }

  // Level check (skip the 44-byte WAV header)
  int16_t *samples = (int16_t *)(wav_buffer + 44);
  size_t n = (wav_size - 44) / 2;
  int peak = 0;
  int64_t sum = 0;
  for (size_t i = 0; i < n; i++) {
    int v = abs(samples[i]);
    if (v > peak) peak = v;
    sum += v;
  }
  Serial.printf("samples=%u  peak=%d  avg=%d\n", (unsigned)n, peak, (int)(sum / n));


 // making it louder
  // Peak measured after the first 0.5 s (ignores the start-up pop)
  const size_t skip = SAMPLE_RATE / 2;
  int peak2 = 0;
  for (size_t i = skip; i < n; i++) {
    int v = abs(samples[i]);
    if (v > peak2) peak2 = v;
  }

  float gain = (peak2 > 0) ? (30000.0f / peak2) : 1.0f;
  if (gain > 40.0f) gain = 40.0f;
  if (gain < 1.0f) gain = 1.0f;
  Serial.printf("peak2=%d gain x%.1f\n", peak2, gain);

  for (size_t i = 0; i < n; i++) {
    if (i < SAMPLE_RATE / 8) { samples[i] = 0; continue; }  // mute first ~125 ms
    int32_t v = (int32_t)(samples[i] * gain);
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    samples[i] = (int16_t)v;
  }


  

  Serial.println("start playing");
  i2s1.playWAV(wav_buffer, wav_size);
  Serial.println("done");

  free(wav_buffer);
  delay(2000);
}