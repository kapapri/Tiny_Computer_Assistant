#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

// connected to my phone data
const char* ssid     = "Emmy's A54";
const char* password = "downTown";

// Weather app for Munich
const char* url =
  "https://api.open-meteo.com/v1/forecast?latitude=48.14&longitude=11.58"
  "&current=temperature_2m,wind_speed_10m,weather_code&timezone=auto";

void getWeather() {
  WiFiClientSecure client;
  client.setInsecure();            
  HTTPClient http;
  http.begin(client, url);

  //the board sends an HTTPS request to a free weather API, gets back JSON text, and picks out the temperature
  int code = http.GET();
  if (code == 200) {
    JsonDocument doc;
    deserializeJson(doc, http.getString());
    float temp = doc["current"]["temperature_2m"];
    float wind = doc["current"]["wind_speed_10m"];
    int   wmo  = doc["current"]["weather_code"];
    Serial.printf("Temp: %.1f C, Wind: %.1f km/h, Code: %d\n", temp, wind, wmo);
  } else {
    Serial.printf("HTTP error: %d\n", code);
  }
  http.end();
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.println(WiFi.localIP());
}

void loop() {
  getWeather();
  delay(60 * 1000);           // update every minute
}