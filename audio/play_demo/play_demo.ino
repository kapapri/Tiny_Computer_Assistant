#include arduino
#include <ESP_I2S.h>
#include "sound.h"

#define I2S_BCLK 7
#define I2S_LRC  4
#define I2S_DOUT 2

I2SClass i2s;

void playScaled(const uint8_t* data, size_t len, float vol) {
  static int16_t buf[512];
  size_t n = len / 2;
  for (size_t i = 0; i < n; i += 512) {
    size_t c = (n - i < 512) ? (n - i) : 512;
    memcpy(buf, data + i * 2, c * 2);
    for (size_t j = 0; j < c; j++) buf[j] = (int16_t)(buf[j] * vol);
    i2s.write((uint8_t*)buf, c * 2);
  }
}

void setup() {
  Serial.begin(115200);

  i2s.setPins(I2S_BCLK, I2S_LRC, I2S_DOUT);

  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_16BIT,
                 I2S_SLOT_MODE_MONO, I2S_STD_SLOT_BOTH)) {
    Serial.println("I2S init failed");
    while (1) delay(1000);
  }

  Serial.println("Playing...");
  playScaled(sound_raw, sound_raw_len, 0.3);  Serial.println("Done");
}

void loop() {
  // Play again every 5 seconds
  delay(5000);
  playScaled(sound_raw, sound_raw_len, 0.3);}