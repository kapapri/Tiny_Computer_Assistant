#pragma once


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


