#pragma once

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