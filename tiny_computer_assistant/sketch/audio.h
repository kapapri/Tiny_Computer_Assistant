#pragma once

// Audio pins
#define I2S_BCLK 7
#define I2S_LRC  4
#define I2S_DOUT 2

// ---- Voice record  ----

#define MIC_CLK  42
#define MIC_DATA 41
#define SAMPLE_RATE 16000
#define MAX_REC_SEC 4          // max recording length while holding the button
#define MIN_REC_MS  300        // shorter presses are ignored


const size_t REC_MAX_BYTES = (size_t)SAMPLE_RATE * 2 * MAX_REC_SEC;
int16_t* recBuf = nullptr;     // lives in PSRAM
volatile bool soundPlaying = false;

I2SClass mic;                  // PDM microphone (must be initialised FIRST)
I2SClass i2s;                  // speaker (MAX98357)
float volume = 0.5;            // 0.0 to 1.0

void beep() {                  // short 880 Hz beep = "speak now"
  const int n = SAMPLE_RATE * 120 / 1000;
  static int16_t buf[SAMPLE_RATE * 120 / 1000];
  for (int i = 0; i < n; i++)
    buf[i] = (int16_t)(8000 * sinf(2.0f * M_PI * 880 * i / SAMPLE_RATE));
  i2s.write((uint8_t*)buf, n * 2);
  vTaskDelay(pdMS_TO_TICKS(150));   // let it finish so the mic doesn't hear it
}

void playTone(float freq, int ms) {
  static int16_t buf[SAMPLE_RATE * 200 / 1000];       // up to 200 ms per tone
  int n = SAMPLE_RATE * ms / 1000;
  if (n > (int)(sizeof(buf) / 2)) n = sizeof(buf) / 2;
  for (int i = 0; i < n; i++) {
    float env = min(1.0f, min(i / (n * 0.1f), (n - i) / (n * 0.3f)));   // fade in / out
    buf[i] = (int16_t)(14000 * volume * env * sinf(2.0f * M_PI * freq * i / SAMPLE_RATE));
  }
  i2s.write((uint8_t*)buf, n * 2);
}

void doneChime() {            // two rising notes = "got it"
  playTone(660, 100);
  playTone(880, 160);
}

void errorSound() {           // two falling notes = "something went wrong"
  playTone(300, 140);
  playTone(200, 200);
}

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

// Plays the startup sound once in the background so the animation keeps running
void soundTask(void* param) {
  soundPlaying = true;
  playScaled(sound_raw, sound_raw_len, volume);
  soundPlaying = false;
  vTaskDelete(NULL);
}