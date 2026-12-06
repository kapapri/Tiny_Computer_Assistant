#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <ESP_I2S.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#include "secrets.h"
#include "config.h"
#include "frames.h"
#include "sound.h"
#include "display.h"
#include "audio.h"
#include "network.h"
#include "voice.h"

#define ANIM_MS 4000
unsigned long animStart = 0;
bool eyesMode = false;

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