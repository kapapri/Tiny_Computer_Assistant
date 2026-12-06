//The PC runs server.py with the phone wifi
//The board starts, joins WiFi, and waits.
//Press the button, then say the command. A short beep tells you when to speak.
//The board records 3 seconds and sends them to the PC.
//The PC answers with the command.
//The board runs it. For weather, it fetches the weather and the PC turns the sentence into audio, which the board plays.


#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <math.h>
#include "ESP_I2S.h"

// connected to my phone data
const char* ssid     = "Emmy's A54";
const char* password = "downTown";
const char* SERVER    = "http://10.130.164.207:5000";

#define MIC_CLK  42
#define MIC_DATA 41
#define I2S_BCLK 7
#define I2S_LRC  4
#define I2S_DOUT 2

int BUTTON_PIN = 43;

#define MIC_RATE 16000
#define TTS_RATE 22050
#define REC_TIME 3        // seconds to record after the button press

I2SClass i2s;             // microphone
I2SClass i2s1;            // speaker

// ---------- helpers ----------
void beep() {             // short 880 Hz beep = "speak now"
  const int n = TTS_RATE * 120 / 1000;
  int16_t buf[n];
  for (int i = 0; i < n; i++)
    buf[i] = (int16_t)(8000 * sinf(2.0f * M_PI * 880 * i / TTS_RATE));
  i2s1.write((uint8_t*)buf, sizeof(buf));
  delay(150);             // let the beep finish so the mic doesn't hear it
}

void amplify(int16_t* s, size_t n) {
  const size_t skip = MIC_RATE / 2;
  int peak = 0;
  for (size_t i = skip; i < n; i++) peak = max(peak, abs((int)s[i]));
  float gain = (peak > 0) ? constrain(30000.0f / peak, 1.0f, 40.0f) : 1.0f;
  for (size_t i = 0; i < n; i++) {
    if (i < MIC_RATE / 8) { s[i] = 0; continue; }       // mute the start-up pop
    s[i] = (int16_t)constrain((int32_t)(s[i] * gain), -32768, 32767);
  }
}

String getWeather() {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.begin(client, "https://api.open-meteo.com/v1/forecast?latitude=48.14&longitude=11.58&current=temperature_2m,wind_speed_10m&timezone=auto");
  String result = "";
  if (http.GET() == 200) {
    JsonDocument doc;
    deserializeJson(doc, http.getString());
    result = "It is " + String((int)round(doc["current"]["temperature_2m"].as<float>())) +
         " degrees in Munich, with wind at " +
         String((int)round(doc["current"]["wind_speed_10m"].as<float>())) +
         " kilometers per hour.";
  }
  http.end();
  return result;
}

String askServer(uint8_t* wav, size_t size) {
  HTTPClient http;
  http.begin(String(SERVER) + "/command");
  http.addHeader("Content-Type", "audio/wav");
  http.setTimeout(30000);
  int code = http.POST(wav, size);
  String command = "error";
  if (code == 200) {
    JsonDocument doc;
    deserializeJson(doc, http.getString());
    Serial.println("Heard: " + doc["text"].as<String>());
    command = doc["command"].as<String>();
  } else {
    Serial.printf("Server error: %d (is server.py running?)\n", code);
  }
  http.end();
  return command;
}

void speak(const String& text) {
  Serial.println("Saying: " + text);
  HTTPClient http;
  http.begin(String(SERVER) + "/speak");
  http.addHeader("Content-Type", "text/plain");
  http.setTimeout(30000);
  int code = http.POST(text);
  if (code == 200) {
    int len = http.getSize();
    if (len > 44) {
      uint8_t* buf = (uint8_t*)ps_malloc(len);
      if (buf) {
        WiFiClient* stream = http.getStreamPtr();
        int got = 0;
        while (http.connected() && got < len) {
          size_t avail = stream->available();
          if (avail) got += stream->readBytes(buf + got, min(avail, (size_t)(len - got)));
          else delay(1);
        }
        i2s1.playWAV(buf, got);
        free(buf);
      } else Serial.println("Not enough PSRAM");
    }
  } else {
    Serial.printf("Speak error: %d\n", code);
  }
  http.end();
}

void handleCommand(const String& cmd) {
  if (cmd == "weather") {
    String w = getWeather();
    speak(w != "" ? w : "Sorry, I could not get the weather.");
  } else if (cmd == "music_on") {
    speak("Starting music.");        // TODO: start the radio here
  } else if (cmd == "music_off") {
    speak("Stopping music.");        // TODO: stop the radio here
  } else if (cmd == "none") {
    speak("Sorry, I did not understand.");
  }
}

// ---------- main ----------
void setup() {
  Serial.begin(115200);
  delay(2000);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  i2s.setPinsPdmRx(MIC_CLK, MIC_DATA);
  if (!i2s.begin(I2S_MODE_PDM_RX, MIC_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    Serial.println("Mic init failed"); while (1) delay(1000);
  }
  i2s1.setPins(I2S_BCLK, I2S_LRC, I2S_DOUT);
  if (!i2s1.begin(I2S_MODE_STD, TTS_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    Serial.println("Speaker init failed"); while (1) delay(1000);
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nConnected: " + WiFi.localIP().toString());
  Serial.println("Ready. Press the button and speak.");
}

void loop() {
  if (digitalRead(BUTTON_PIN) != LOW) return;
  delay(30);                                           // debounce
  if (digitalRead(BUTTON_PIN) != LOW) return;

  beep();
  Serial.println("Listening...");
  size_t size = 0;
  uint8_t* wav = i2s.recordWAV(REC_TIME, &size);
  if (wav && size > 44) {
    amplify((int16_t*)(wav + 44), (size - 44) / 2);
    handleCommand(askServer(wav, size));
  } else {
    Serial.println("Recording failed (is PSRAM enabled?)");
  }
  if (wav) free(wav);

  while (digitalRead(BUTTON_PIN) == LOW) delay(10);   // wait until released
  Serial.println("Ready.");
}