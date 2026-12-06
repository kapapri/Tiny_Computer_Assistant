// OLED robot eyes (procedural, Adafruit GFX) for SH1107 128x128
// Made with the free OLED Robot Eyes Generator:
// https://www.oledanimationmaker.com/tools/oled-robot-eyes/
// Wiring (I2C): VCC -> 3.3V or 5V, GND -> GND
//   Uno / Nano      SDA = A4      SCL = A5
//   ESP32           SDA = GPIO21  SCL = GPIO22
//   ESP8266 NodeMCU SDA = D2      SCL = D1
//   Pico (Arduino)  SDA = GP4     SCL = GP5

// Libraries: Adafruit SH110X + Adafruit GFX (Library Manager)
#include <math.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#define OLED_SDA 5
#define OLED_SCL 6

#define SCREEN_W 128
#define SCREEN_H 128
Adafruit_SH1107 display = Adafruit_SH1107(SCREEN_W, SCREEN_H, &Wire, -1); // 2 KB buffer: use an ESP32, ESP8266 or Pico

// ---- settings from the generator ----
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
  if (x + w > SCREEN_W) w = SCREEN_W - x;
  if (y + h > SCREEN_H) h = SCREEN_H - y;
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
    float cx = SCREEN_W / 2.0f + (e == 0 ? -off : off) + gx;
    float cy = SCREEN_H / 2.0f + EYE_Y + gy + bob;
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

void setup() {
  Wire.begin(OLED_SDA, OLED_SCL);

  if (TOUCH_PIN >= 0) pinMode(TOUCH_PIN, INPUT);
  display.begin(0x3C, true); // 128x128 SH1107 boards are often 0x3D
  randomSeed(analogRead(A0));
  for (int i = 0; i < 9; i++) cur[i] = MOODS[SEQ_MOOD[0]][i];
  unsigned long now = millis();
  seqStart = now;
  nextBlink = now + 1000;
  nextLook = now + 800;
}

void loop() {
  unsigned long now = millis();
  if (TOUCH_PIN >= 0 && digitalRead(TOUCH_PIN) == HIGH) reactUntil = now + 2000;
  if (now - lastTick < 33) return;    // about 30 frames per second
  lastTick = now;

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
