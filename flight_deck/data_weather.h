// data_weather.h — full weather conditions + 3-day forecast for the weather
// page, from the free keyless Open-Meteo API (refreshes ~15 min, and when the
// home location moves). RainViewer stays the precipitation imagery; this adds
// temperature, feels-like, humidity, wind, pressure and the daily forecast.
#pragma once
#include <Arduino.h>

struct WxDay  { float tminC, tmaxC; int rainPct; int code; };
struct WxHour { int hour; float tempC; int rainPct; };   // local hour 0-23
struct WxData {
  bool  valid = false;
  float tempC = 0, feelsC = 0, windKmh = 0, pressHpa = 0, precipMm = 0;
  int   hum = 0, windDeg = 0, code = 0;
  WxDay  day[3];             // 0 = today, 1 = tomorrow, 2 = day after
  WxHour hrs[4];             // +3h, +6h, +9h, +12h from now
  char  sunrise[6] = "";     // "07:32" local
  char  sunset[6]  = "";
  float uvMax = 0;           // today's max UV index
};

void          wxDataBegin();          // start the fetch task (call in setup)
const WxData& wxData();               // latest conditions (check .valid)
const char*   wxCodeName(int code);   // WMO weather code -> short text
