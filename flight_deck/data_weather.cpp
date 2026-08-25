// data_weather.cpp — Open-Meteo conditions + forecast. See data_weather.h.
#include "data_weather.h"
#include "config.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

static WxData s_wx;

const WxData& wxData() { return s_wx; }

const char* wxCodeName(int c) {
  if (c == 0)              return "clear";
  if (c <= 2)              return "partly cloudy";
  if (c == 3)              return "overcast";
  if (c == 45 || c == 48)  return "fog";
  if (c >= 51 && c <= 57)  return "drizzle";
  if (c >= 61 && c <= 67)  return "rain";
  if (c >= 71 && c <= 77)  return "snow";
  if (c >= 80 && c <= 82)  return "showers";
  if (c == 85 || c == 86)  return "snow showers";
  if (c >= 95)             return "thunderstorm";
  return "-";
}

static bool wxFetchData() {
  char url[512];                      // the full parameter list is ~410 chars
  snprintf(url, sizeof(url),
    "http://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
    "&current=temperature_2m,apparent_temperature,relative_humidity_2m,"
    "precipitation,weather_code,wind_speed_10m,wind_direction_10m,pressure_msl"
    "&daily=temperature_2m_min,temperature_2m_max,precipitation_probability_max,weather_code,"
    "sunrise,sunset,uv_index_max"
    "&hourly=temperature_2m,precipitation_probability"
    "&forecast_days=3&timezone=auto", wxCtrLat(), wxCtrLon());
  WiFiClient cli; HTTPClient http; http.setTimeout(8000);
  if (!http.begin(cli, url)) return false;
  int code = http.GET();
  if (code != 200) { Serial.printf("[wxd] HTTP %d\n", code); http.end(); return false; }
  String body = http.getString();
  http.end();
  DynamicJsonDocument d(32768);       // hourly arrays for 3 days need room
  if (deserializeJson(d, body)) { Serial.println("[wxd] json err"); return false; }
  JsonObject cur = d["current"];
  if (cur.isNull()) return false;
  s_wx.tempC    = cur["temperature_2m"]        | 0.0f;
  s_wx.feelsC   = cur["apparent_temperature"]  | 0.0f;
  s_wx.hum      = cur["relative_humidity_2m"]  | 0;
  s_wx.precipMm = cur["precipitation"]         | 0.0f;
  s_wx.code     = cur["weather_code"]          | 0;
  s_wx.windKmh  = cur["wind_speed_10m"]        | 0.0f;
  s_wx.windDeg  = cur["wind_direction_10m"]    | 0;
  s_wx.pressHpa = cur["pressure_msl"]          | 0.0f;
  JsonObject dl = d["daily"];
  for (int i = 0; i < 3; i++) {
    s_wx.day[i].tminC   = dl["temperature_2m_min"][i]              | 0.0f;
    s_wx.day[i].tmaxC   = dl["temperature_2m_max"][i]              | 0.0f;
    s_wx.day[i].rainPct = dl["precipitation_probability_max"][i]   | 0;
    s_wx.day[i].code    = dl["weather_code"][i]                    | 0;
  }
  // sunrise/sunset: ISO "2026-07-10T07:32" -> "07:32"; UV max (today)
  const char* sr = dl["sunrise"][0] | ""; const char* ss = dl["sunset"][0] | "";
  if (strlen(sr) >= 16) strlcpy(s_wx.sunrise, sr + 11, sizeof(s_wx.sunrise));
  if (strlen(ss) >= 16) strlcpy(s_wx.sunset,  ss + 11, sizeof(s_wx.sunset));
  s_wx.uvMax = dl["uv_index_max"][0] | 0.0f;

  // hourly strip: +3/+6/+9/+12 h from now (hourly[] starts at 00:00 local today)
  const char* nowIso = cur["time"] | "";                 // "2026-07-10T16:00"
  int nowH = (strlen(nowIso) >= 13) ? atoi(nowIso + 11) : 0;
  JsonObject hl = d["hourly"];
  for (int k = 0; k < 4; k++) {
    int idx = nowH + 3 * (k + 1);                        // may run into tomorrow
    s_wx.hrs[k].hour    = idx % 24;
    s_wx.hrs[k].tempC   = hl["temperature_2m"][idx]           | 0.0f;
    s_wx.hrs[k].rainPct = hl["precipitation_probability"][idx]| 0;
  }
  s_wx.valid = true;
  Serial.printf("[wxd] %.1fC %s hum %d%% wind %.0f\n",
                s_wx.tempC, wxCodeName(s_wx.code), s_wx.hum, s_wx.windKmh);
  return true;
}

static void wxDataTask(void*) {
  float lastLat = 1e9, lastLon = 1e9; uint32_t lastOk = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(3000));
    if (WiFi.status() != WL_CONNECTED) continue;
    bool moved = (lastLat != wxCtrLat() || lastLon != wxCtrLon());
    if (!moved && s_wx.valid && millis() - lastOk < 15UL * 60000UL) continue;   // ~15 min refresh
    if (wxFetchData()) { lastOk = millis(); lastLat = wxCtrLat(); lastLon = wxCtrLon(); }
    else vTaskDelay(pdMS_TO_TICKS(30000));                                      // back off on failure
  }
}

void wxDataBegin() {
  xTaskCreatePinnedToCore(wxDataTask, "wxdata", 8192, nullptr, 1, nullptr, 0);
}
