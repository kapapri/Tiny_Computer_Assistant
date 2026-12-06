#include <ESP_I2S.h>
#include "frames.h"
#include "sound.h"

// Audio pins
#define I2S_BCLK 7
#define I2S_LRC  4
#define I2S_DOUT 2


#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// Screen pins
#define OLED_SDA 5
#define OLED_SCL 6

#define SCREEN_WIDTH 128  // OLED display width, in pixels
#define SCREEN_HEIGHT 128 // OLED display height, in pixels
#define OLED_RESET -1     // can set an oled reset pin if desired
Adafruit_SH1107 display = Adafruit_SH1107(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET, 1000000, 100000);

int buttonpin = 43;

// wifi stuff
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

// connected to my phone data
const char* WIFI_SSID = "Emmy's A54";
const char* WIFI_PASS = "downTown";
const char* SERVER    = "http://10.130.164.207:5000";

// weather location
const char* CITY = "Munich";
const char* WEATHER_URL =
  "https://api.open-meteo.com/v1/forecast?latitude=48.14&longitude=11.58&current=temperature_2m,wind_speed_10m&timezone=auto";

// ---------- CRT turn-on / turn-off transition ----------
const uint8_t bayer4[4][4] = {
  { 0,  8,  2, 10},
  {12,  4, 14,  6},
  { 3, 11,  1,  9},
  {15,  7, 13,  5}
};

float easeOut(float k) { return 1.0f - (1.0f - k) * (1.0f - k); }

void crtTurnOn(uint16_t durationMs = 1000) {
  const uint32_t start = millis();
  uint32_t t;
  while ((t = millis() - start) < durationMs) {
    float p = (float)t / durationMs;
    display.clearDisplay();

    if (p < 0.30f) {                       // dot -> horizontal line
      float k = easeOut(p / 0.30f);
      int w = 2 + (int)(k * (SCREEN_WIDTH - 2));
      display.fillRect((SCREEN_WIDTH - w) / 2, SCREEN_HEIGHT / 2 - 1, w, 2, SH110X_WHITE);

    } else if (p < 0.75f) {                // line -> full screen
      float k = easeOut((p - 0.30f) / 0.45f);
      int h = 2 + (int)(k * (SCREEN_HEIGHT - 2));
      display.fillRect(0, (SCREEN_HEIGHT - h) / 2, SCREEN_WIDTH, h, SH110X_WHITE);

    } else {                               // white flash dissolves to black
      float k = (p - 0.75f) / 0.25f;
      int threshold = (int)(k * 16);
      display.fillScreen(SH110X_WHITE);
      for (int y = 0; y < SCREEN_HEIGHT; y++)
        for (int x = 0; x < SCREEN_WIDTH; x++)
          if (bayer4[y & 3][x & 3] < threshold) display.drawPixel(x, y, SH110X_BLACK);
    }
    display.display();
  }
  display.clearDisplay();
  display.display();
}

void crtTurnOff(uint16_t durationMs = 600) {
  const uint32_t start = millis();
  uint32_t t;
  while ((t = millis() - start) < durationMs) {
    float p = (float)t / durationMs;
    display.clearDisplay();
    if (p < 0.6f) {
      float k = easeOut(p / 0.6f);
      int h = SCREEN_HEIGHT - (int)(k * (SCREEN_HEIGHT - 2));
      display.fillRect(0, (SCREEN_HEIGHT - h) / 2, SCREEN_WIDTH, h, SH110X_WHITE);
    } else {
      float k = easeOut((p - 0.6f) / 0.4f);
      int w = SCREEN_WIDTH - (int)(k * (SCREEN_WIDTH - 2));
      display.fillRect((SCREEN_WIDTH - w) / 2, SCREEN_HEIGHT / 2 - 1, w, 2, SH110X_WHITE);
    }
    display.display();
  }
  display.clearDisplay();
  display.display();
}
// ---------- END OF CRT turn-on / turn-off transition ----------


// ---- settings from the face generator ----
const int EYE_W = 36;
const int EYE_H = 36;
const int RADIUS = 8;
const int GAP = 14;
const int EYE_Y = 0;      // vertical offset from the centre
const bool CYCLOPS = false;
const bool PUPIL = false;
const int PUPIL_R = 7;
const unsigned long BLINK_MS = 4400; // average time between blinks, 0 = never
const bool LOOK_AROUND = true;
const int LOOK_X = 12, LOOK_Y = 4;
const float BOB = 1.0f;   // breathing bob in pixels
const float SPEED = 0.8f;
const int TOUCH_PIN = -1;

enum { NEUTRAL, HAPPY, ANGRY, SAD, SURPRISED, SUSPICIOUS, SLEEPY, LOVE, CONFUSED };
// width%, height%, top lid%, inner lid%, outer lid%, bottom lid%, left eye%, right eye%, heart
const int8_t MOODS[9][9] = {
  {100, 100, 0, 0, 0, 0, 100, 100, 0}, // neutral
  {100, 100, 0, 0, 0, 45, 100, 100, 0}, // happy
  {100, 95, 0, 50, 0, 0, 100, 100, 0}, // angry
  {100, 90, 0, 0, 45, 0, 100, 100, 0}, // sad
  {112, 120, 0, 0, 0, 0, 100, 100, 0}, // surprised
  {100, 100, 40, 0, 0, 20, 100, 100, 0}, // suspicious
  {100, 100, 62, 0, 0, 0, 100, 100, 0}, // sleepy
  {100, 100, 0, 0, 0, 0, 100, 100, 100}, // love
  {100, 100, 0, 30, 0, 0, 75, 112, 0} // confused
};
const uint8_t SEQ_MOOD[] = {NEUTRAL};
const uint16_t SEQ_MS[] = {60000};
const uint8_t SEQ_N = 1;

float cur[9];
float gx = 0, gy = 0, tgx = 0, tgy = 0;
uint8_t seqI = 0;
int8_t overrideMood = -1;
bool blinking = false;
unsigned long seqStart = 0, nextBlink = 0, blinkStart = 0, nextLook = 0, lastTick = 0, reactUntil = 0;

static inline int I(float v) { return (int)floorf(v + 0.5f); }

void fRect(int x, int y, int w, int h, uint8_t c) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > SCREEN_WIDTH) w = SCREEN_WIDTH - x;
  if (y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
  if (w <= 0 || h <= 0) return;
  display.fillRect(x, y, w, h, c ? SH110X_WHITE : SH110X_BLACK);
}

void fRRect(int x, int y, int w, int h, int r, uint8_t c) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (w <= 0 || h <= 0) return;
  int m = ((w < h ? w : h) - 2) / 2;
  if (r > m) r = m;
  if (r < 1) { fRect(x, y, w, h, c); return; }
  display.fillRoundRect(x, y, w, h, r, c ? SH110X_WHITE : SH110X_BLACK);
}

void fCircle(int x, int y, int r, uint8_t c) {
  if (x < 0 || y < 0 || r < 1) return;
  display.fillCircle(x, y, r, c ? SH110X_WHITE : SH110X_BLACK);
}

void fTri(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t c) {
  display.fillTriangle(x0, y0, x1, y1, x2, y2, c ? SH110X_WHITE : SH110X_BLACK);
}

void drawHeart(int cx, int cy, int s) {
  int R = s / 4;
  if (R < 2) R = 2;
  fCircle(cx - R, cy - R / 2, R, 1);
  fCircle(cx + R, cy - R / 2, R, 1);
  fTri(cx - 2 * R, cy - R / 2, cx + 2 * R, cy - R / 2, cx, cy + R * 3 / 2, 1);
}

void drawEyes(float bf, float bob) {
  int n = CYCLOPS ? 1 : 2;
  for (int e = 0; e < n; e++) {
    float sc = CYCLOPS ? 1.0f : (e == 0 ? cur[6] : cur[7]) / 100.0f;
    float w = EYE_W * cur[0] / 100.0f;
    float h = EYE_H * cur[1] / 100.0f * sc * bf;
    float off = CYCLOPS ? 0.0f : (GAP / 2.0f + EYE_W / 2.0f);
    float cx = SCREEN_WIDTH / 2.0f + (e == 0 ? -off : off) + gx;
    float cy = SCREEN_HEIGHT / 2.0f + EYE_Y + gy + bob;
    int wi = I(w), hi = I(h);
    if (hi < 1) hi = 1;
    int x = I(cx - w / 2.0f), y = I(cy - h / 2.0f);
    if (cur[8] > 50) { drawHeart(I(cx), I(cy), wi); continue; }
    fRRect(x, y, wi, hi, RADIUS, 1);
    if (PUPIL) fCircle(I(cx + gx * 0.6f), I(cy + gy * 0.6f), PUPIL_R, 0);
    if (cur[3] > 1) {               // inner lid: angry
      int ih = I(hi * cur[3] / 100.0f);
      if (e == 0) fTri(x - 1, y - 1, x + wi, y - 1, x + wi, y - 1 + ih, 0);
      else        fTri(x + wi, y - 1, x - 1, y - 1, x - 1, y - 1 + ih, 0);
    }
    if (cur[4] > 1) {               // outer lid: sad
      int oh = I(hi * cur[4] / 100.0f);
      if (e == 0) fTri(x + wi, y - 1, x - 1, y - 1, x - 1, y - 1 + oh, 0);
      else        fTri(x - 1, y - 1, x + wi, y - 1, x + wi, y - 1 + oh, 0);
    }
    int th = I(hi * cur[2] / 100.0f); // flat top lid: sleepy, suspicious
    if (th > 0) fRect(x - 1, y - 1, wi + 2, th + 1, 0);
    int bh = I(hi * cur[5] / 100.0f); // bottom lid: happy arches
    if (bh > 0) {
      int bw = wi + 4, bhh = hi + bh;
      fRRect(x - 2, y + hi - bh, bw, bhh, (bw < bhh ? bw : bhh) / 2, 0);
    }
  }
}

uint8_t currentMood(unsigned long now) {
  if (now < reactUntil) return HAPPY;
  if (overrideMood >= 0) return overrideMood;
  if (SEQ_N > 1 && now - seqStart >= (unsigned long)(SEQ_MS[seqI] / SPEED)) {
    seqI = (seqI + 1) % SEQ_N;
    seqStart = now;
  }
  return SEQ_MOOD[seqI];
}

// ---- END OF face generator ----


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


#define ANIM_MS 4000
unsigned long animStart = 0;
bool eyesMode = false;

char infoText[128] = "";
volatile unsigned long infoUntil = 0;
volatile bool thinking = false;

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


String getWeather() {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.begin(client, WEATHER_URL);
  String result = "";
  if (http.GET() == 200) {
    JsonDocument doc;
    deserializeJson(doc, http.getString());
    int t = (int)roundf(doc["current"]["temperature_2m"].as<float>());
    int w = (int)roundf(doc["current"]["wind_speed_10m"].as<float>());
    result = "There's a temperature of " + String(t) + " degrees and wind of " +
             String(w) + " km/h.";  }
  http.end();
  
  return result;
}

String askServer(const uint8_t* pcm, size_t len) {
  HTTPClient http;
  http.begin(String(SERVER) + "/command");
  http.addHeader("Content-Type", "application/octet-stream");
  http.setTimeout(30000);
  int code = http.POST((uint8_t*)pcm, len);
  String cmd = "error";
  if (code == 200) {
    JsonDocument doc;
    deserializeJson(doc, http.getString());
    Serial.println("Heard: " + doc["text"].as<String>());
    cmd = doc["command"].as<String>();
  } else {
    Serial.printf("Server error: %d (is server.py running?)\n", code);
  }
  http.end();
  return cmd;
}


void handleCommand(const String& cmd) {
  if (cmd == "weather") {
    String w = getWeather();                       // still "thinking" while this runs
    thinking = false;
    if (w == "") {
      errorSound();
      overrideMood = SAD;
      vTaskDelay(pdMS_TO_TICKS(2000));
    } else {
      snprintf(infoText, sizeof(infoText), "%s", w.c_str());
      infoUntil = millis() + 8000;                 // show text for 8 seconds
      doneChime();
    }
  } else {
    thinking = false;
    errorSound();                                  // didn't understand / server error
    overrideMood = SAD;
    vTaskDelay(pdMS_TO_TICKS(2000));
  }
}

// Press button once = record, send to the PC, react to the answer
void voiceTask(void* param) {
  const size_t CHUNK = 1024;

  for (;;) {
    if (soundPlaying || digitalRead(buttonpin) != LOW) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    vTaskDelay(pdMS_TO_TICKS(30));                       // debounce
    if (digitalRead(buttonpin) != LOW) continue;
      beep();


    // ---- throw away old audio sitting in the mic buffer ----
    static uint8_t junk[CHUNK];
    for (int i = 0; i < 4; i++) mic.readBytes((char*)junk, CHUNK);

    // ---- record for a fixed time ----
    Serial.println("REC... speak now");
    overrideMood = SURPRISED;
    size_t bytes = 0;
    unsigned long t0 = millis();
    while (bytes + CHUNK <= REC_MAX_BYTES && millis() - t0 < (MAX_REC_SEC * 1000UL + 1000)) {
      bytes += mic.readBytes((char*)recBuf + bytes, CHUNK);
    }
    size_t n = bytes / 2;                                // number of samples
    if (n == 0) { overrideMood = -1; continue; }

    // ---- measure the level ----
    size_t skip = (n > SAMPLE_RATE) ? SAMPLE_RATE / 2 : SAMPLE_RATE / 8;
    int peak = 0;
    for (size_t i = skip; i < n; i++) {
      int v = abs(recBuf[i]);
      if (v > peak) peak = v;
    }
    float gain = (peak > 0) ? (30000.0f / peak) : 1.0f;
    if (gain > 40.0f) gain = 40.0f;
    if (gain < 1.0f) gain = 1.0f;
    Serial.printf("samples=%u peak=%d gain x%.1f\n", (unsigned)n, peak, gain);

    // ---- too quiet? probably nobody spoke ----
    if (peak < 500) {                                    // tune using the printed peak values
      Serial.println("Heard nothing, ignoring.");
      errorSound();
      overrideMood = -1;
      while (digitalRead(buttonpin) == LOW) vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }

    // ---- make it louder ----
    for (size_t i = 0; i < n; i++) {
      if (i < SAMPLE_RATE / 8) { recBuf[i] = 0; continue; }   // mute start-up pop
      int32_t v = (int32_t)(recBuf[i] * gain);
      if (v > 32767) v = 32767;
      if (v < -32768) v = -32768;
      recBuf[i] = (int16_t)v;
    }

        // ---- send to the PC and react ----
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("No WiFi");
      errorSound();
      overrideMood = SAD;
      vTaskDelay(pdMS_TO_TICKS(2000));
    } else {
      thinking = true;                             // start the loading animation
      handleCommand(askServer((uint8_t*)recBuf, n * 2));
      thinking = false;                            // safety, in case a path missed it
    }
    overrideMood = -1;

    // wait for the button to be released, then a short cooldown
    while (digitalRead(buttonpin) == LOW) vTaskDelay(pdMS_TO_TICKS(10));
    vTaskDelay(pdMS_TO_TICKS(300));
  }
}

void eyesInit() {
  if (TOUCH_PIN >= 0) pinMode(TOUCH_PIN, INPUT);
  randomSeed(analogRead(A0));
  for (int i = 0; i < 9; i++) cur[i] = MOODS[SEQ_MOOD[0]][i];
  unsigned long now = millis();
  seqStart = now;
  nextBlink = now + 1000;
  nextLook = now + 800;
}

// Draws text with word wrapping: no word is split across lines.
void drawWrapped(const String& text, int x, int y, int maxChars, int lineH) {
  String line = "";
  int start = 0;
  while (start < (int)text.length()) {
    int sp = text.indexOf(' ', start);
    if (sp < 0) sp = text.length();
    String word = text.substring(start, sp);
    int needed = line.length() + word.length() + (line.length() ? 1 : 0);
    if (needed > maxChars) {                  // word doesn't fit, so start a new line
      display.setCursor(x, y);
      display.print(line);
      y += lineH;
      line = word;
    } else {
      if (line.length()) line += " ";
      line += word;
    }
    start = sp + 1;
  }
  if (line.length()) {
    display.setCursor(x, y);
    display.print(line);
  }
}

void eyesLoop() {
  unsigned long now = millis();
  if (TOUCH_PIN >= 0 && digitalRead(TOUCH_PIN) == HIGH) reactUntil = now + 2000;
  if (now - lastTick < 33) return;    // about 30 frames per second
  lastTick = now;

  if (now < infoUntil) {                       // weather screen
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);

    display.setTextSize(2);                    // title
    display.setCursor(4, 8);
    display.print(CITY);
    display.drawFastHLine(4, 28, 120, SH110X_WHITE);

    display.setTextSize(1);                    // sentence, airy line spacing
    drawWrapped(String(infoText), 4, 40, 20, 14);

    display.display();
    return;
  }


  if (thinking) {                                  // spinning dots while waiting
    display.clearDisplay();
    int head = (now / 90) % 8;                     // which dot is the bright one
    for (int i = 0; i < 8; i++) {
      float a = i * PI / 4 - PI / 2;
      int x = 64 + (int)(cosf(a) * 24);
      int y = 56 + (int)(sinf(a) * 24);
      int behind = (head - i + 8) % 8;             // 0 = head, bigger = older
      int r = max(1, 5 - behind);                  // trail gets smaller
      display.fillCircle(x, y, r, SH110X_WHITE);
    }
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(34, 104);
    display.print("thinking");
    for (int d = 0; d < (int)((now / 400) % 4); d++) display.print(".");
    display.display();
    return;
  }

  uint8_t m = currentMood(now);
  float k = 0.22f * SPEED;
  if (k > 1) k = 1;
  for (int i = 0; i < 9; i++) cur[i] += (MOODS[m][i] - cur[i]) * k;

  if (LOOK_AROUND && now >= nextLook) {
    if (random(0, 10) < 3) { tgx = 0; tgy = 0; }
    else { tgx = random(-LOOK_X, LOOK_X + 1); tgy = random(-LOOK_Y, LOOK_Y + 1); }
    nextLook = now + (unsigned long)(random(1200, 3500) / SPEED);
  }
  gx += (tgx - gx) * k;
  gy += (tgy - gy) * k;

  float bf = 1;
  if (BLINK_MS > 0) {
    if (!blinking && now >= nextBlink) { blinking = true; blinkStart = now; }
    if (blinking) {
      float ph = (now - blinkStart) / (150.0f / SPEED);
      if (ph >= 1) {
        blinking = false;
        nextBlink = now + (unsigned long)(random(BLINK_MS * 6 / 10, BLINK_MS * 14 / 10) / SPEED);
      } else bf = 1 - 0.9f * sinf(PI * ph);
    }
  }
  float bob = BOB * sinf(now * 0.0025f * SPEED);

  display.clearDisplay();
  drawEyes(bf, bob);
  display.display();
}

void setup() {
  Serial.begin(115200);
  // Button init
  pinMode(buttonpin, INPUT_PULLUP);  

 // Screen init
  Wire.begin(OLED_SDA, OLED_SCL);
  
  if (!display.begin(0x3C, true)) {
    Serial.println("SH1107 init failed");
    for (;;);
  }
  display.setRotation(0);
  display.clearDisplay();
  display.display();

  // Audio init: mic FIRST (PDM RX only works on I2S port 0)
  mic.setPinsPdmRx(MIC_CLK, MIC_DATA);
  if (!mic.begin(I2S_MODE_PDM_RX, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    Serial.println("Mic init failed");
  }

  i2s.setPins(I2S_BCLK, I2S_LRC, I2S_DOUT);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                 I2S_SLOT_MODE_MONO, I2S_STD_SLOT_BOTH)) {
    Serial.println("I2S init failed");
  }

  recBuf = (int16_t*)ps_malloc(REC_MAX_BYTES);
  if (!recBuf) Serial.println("PSRAM alloc failed (enable PSRAM in Tools menu)");
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  crtTurnOn(1000);   // old-TV power-on effect

  // Play the sound once, right after the TV turns on
  xTaskCreatePinnedToCore(soundTask, "sound", 4096, NULL, 1, NULL, 0);

  animStart = millis();
}



void loop() {
  if (eyesMode) {
    eyesLoop();
    return;
  }

  // after ~4 seconds: CRT turn-off, then switch to the eyes
  if (millis() - animStart >= ANIM_MS) {
    crtTurnOff(600);
    eyesInit();
    eyesMode = true;
        if (recBuf) xTaskCreatePinnedToCore(voiceTask, "voice", 20480, NULL, 1, NULL, 0);
    return;
  }

// windows loading animation
  static uint16_t frameIdx = 0;
  static unsigned long lastMs = 0;
  if (millis() - lastMs >= 67) {
    lastMs = millis();
    display.clearDisplay();
    display.drawBitmap(0, 32, animFrames[frameIdx], 128, 64, SH110X_WHITE);
    display.display();
    frameIdx = (frameIdx + 1) % NUM_FRAMES;
  }



}
