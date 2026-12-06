#pragma once

// Button pin
int buttonpin = 43;


// weather location
const char* CITY = "Munich";
const char* WEATHER_URL =
  "https://api.open-meteo.com/v1/forecast?latitude=48.14&longitude=11.58&current=temperature_2m,wind_speed_10m&timezone=auto";
