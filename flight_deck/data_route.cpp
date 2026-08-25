// data_route.cpp — flight enrichment lookups + airline logos. See data_route.h.
#include "data_route.h"
#include "config.h"
#include "airports.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <PNGdec.h>
#include <pgmspace.h>
#include <new>

// ---- cache ----
static const int RI_MAX = 12;
static RouteInfo s_ri[RI_MAX];
static int       s_riNext = 0;
static char      s_reqCall[10] = "", s_reqHex[8] = "";   // pending lookup (single slot)

// ---- logo slot (one airline at a time — the currently displayed one) ----
static const int LOGO_W = 120, LOGO_H = 40;
static uint16_t* s_logo = nullptr;          // RGB565, black = transparent
static char      s_logoIata[4] = "";        // which airline is baked
static volatile bool s_logoReady = false;
static char      s_logoReq[4] = "";         // pending logo fetch
static PNG*      s_png = nullptr;           // own PNGdec instance (PSRAM)

// ---- airport table lookup (IATA -> lat/lon) ----
bool airportPos(const char* iata, float& lat, float& lon) {
  if (!iata || strlen(iata) < 3) return false;
  for (int i = 0; i < N_AIRPORTS; i++) {
    if ((char)pgm_read_byte(&AIRPORT_CODE[i*3])   == iata[0] &&
        (char)pgm_read_byte(&AIRPORT_CODE[i*3+1]) == iata[1] &&
        (char)pgm_read_byte(&AIRPORT_CODE[i*3+2]) == iata[2]) {
      lat = (int16_t)pgm_read_word(&AIRPORT_POS[i*2])   * 0.01f;
      lon = (int16_t)pgm_read_word(&AIRPORT_POS[i*2+1]) * 0.01f;
      return true;
    }
  }
  return false;
}

// ---- small helpers ----
static bool httpsJson(const char* url, const char* hdrKey, const char* hdrVal,
                      DynamicJsonDocument& doc) {
  WiFiClientSecure cli; cli.setInsecure();
  HTTPClient http; http.setTimeout(8000);
  if (!http.begin(cli, url)) return false;
  if (hdrKey) http.addHeader(hdrKey, hdrVal);
  if (!strncmp(url, "https://fr24api", 15)) http.addHeader("Accept-Version", "v1");
  int code = http.GET();
  if (code != 200) { Serial.printf("[route] %d %s\n", code, url); http.end(); return false; }
  String body = http.getString();
  http.end();
  return deserializeJson(doc, body) == DeserializationError::Ok;
}
static void cpy(char* dst, size_t n, const char* s) { if (s && *s) strlcpy(dst, s, n); }

// ---- lookup sources (first one that yields a route wins; others fill gaps) ----
static void srcAirlabs(RouteInfo& r) {
  if (!cfg.alKey[0]) return;
  char url[160]; snprintf(url, sizeof(url),
    "https://airlabs.co/api/v9/flight?flight_icao=%s&api_key=%s", r.callsign, cfg.alKey);
  DynamicJsonDocument d(8192);
  if (!httpsJson(url, nullptr, nullptr, d)) return;
  JsonObject o = d["response"];
  if (o.isNull()) return;
  cpy(r.airline,  sizeof(r.airline),  o["airline_name"] | (const char*)nullptr);
  cpy(r.alIata,   sizeof(r.alIata),   o["airline_iata"] | (const char*)nullptr);
  cpy(r.orig,     sizeof(r.orig),     o["dep_iata"]     | (const char*)nullptr);
  cpy(r.dest,     sizeof(r.dest),     o["arr_iata"]     | (const char*)nullptr);
  cpy(r.origCity, sizeof(r.origCity), o["dep_city"]     | (const char*)nullptr);
  cpy(r.destCity, sizeof(r.destCity), o["arr_city"]     | (const char*)nullptr);
  cpy(r.typeName, sizeof(r.typeName), o["model"]        | (const char*)nullptr);
}
static void srcAeroApi(RouteInfo& r) {
  if (!cfg.faKey[0] || r.orig[0]) return;
  char url[128]; snprintf(url, sizeof(url),
    "https://aeroapi.flightaware.com/aeroapi/flights/%s?max_pages=1", r.callsign);
  DynamicJsonDocument d(16384);
  if (!httpsJson(url, "x-apikey", cfg.faKey, d)) return;
  JsonObject f = d["flights"][0];
  if (f.isNull()) return;
  cpy(r.orig,     sizeof(r.orig),     f["origin"]["code_iata"]      | (const char*)nullptr);
  cpy(r.dest,     sizeof(r.dest),     f["destination"]["code_iata"] | (const char*)nullptr);
  cpy(r.origCity, sizeof(r.origCity), f["origin"]["city"]           | (const char*)nullptr);
  cpy(r.destCity, sizeof(r.destCity), f["destination"]["city"]      | (const char*)nullptr);
  if (!r.typeName[0]) cpy(r.typeName, sizeof(r.typeName), f["aircraft_type"] | (const char*)nullptr);
}
static void srcFr24(RouteInfo& r) {
  if (!cfg.frKey[0] || r.orig[0]) return;
  char url[180], bearer[112];
  snprintf(url, sizeof(url),
    "https://fr24api.flightradar24.com/api/live/flight-positions-full?callsigns=%s", r.callsign);
  snprintf(bearer, sizeof(bearer), "Bearer %s", cfg.frKey);
  DynamicJsonDocument d(8192);
  if (!httpsJson(url, "Authorization", bearer, d)) return;
  JsonObject o = d["data"][0];
  if (o.isNull()) return;
  cpy(r.orig, sizeof(r.orig), o["orig_iata"] | (const char*)nullptr);
  cpy(r.dest, sizeof(r.dest), o["dest_iata"] | (const char*)nullptr);
  if (!r.typeName[0]) cpy(r.typeName, sizeof(r.typeName), o["type"] | (const char*)nullptr);
  if (!r.alIata[0])   cpy(r.alIata, sizeof(r.alIata), o["painted_as"] | (const char*)nullptr);
}
static void srcAdsbdb(RouteInfo& r, const char* hex) {
  if (!r.orig[0] || !r.airline[0]) {                    // free keyless fallback
    char url[96]; snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/callsign/%s", r.callsign);
    DynamicJsonDocument d(12288);
    if (httpsJson(url, nullptr, nullptr, d)) {
      JsonObject fr = d["response"]["flightroute"];
      if (!fr.isNull()) {
        if (!r.airline[0]) cpy(r.airline, sizeof(r.airline), fr["airline"]["name"] | (const char*)nullptr);
        if (!r.alIata[0])  cpy(r.alIata,  sizeof(r.alIata),  fr["airline"]["iata"] | (const char*)nullptr);
        if (!r.orig[0]) {
          cpy(r.orig,     sizeof(r.orig),     fr["origin"]["iata_code"]        | (const char*)nullptr);
          cpy(r.origCity, sizeof(r.origCity), fr["origin"]["municipality"]     | (const char*)nullptr);
          cpy(r.dest,     sizeof(r.dest),     fr["destination"]["iata_code"]   | (const char*)nullptr);
          cpy(r.destCity, sizeof(r.destCity), fr["destination"]["municipality"]| (const char*)nullptr);
        }
      }
    }
  }
  if (!r.typeName[0] && hex && hex[0]) {                // full type name from the airframe
    char url[96]; snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/aircraft/%s", hex);
    DynamicJsonDocument d(8192);
    if (httpsJson(url, nullptr, nullptr, d)) {
      JsonObject a = d["response"]["aircraft"];
      if (!a.isNull()) {
        const char* man = a["manufacturer"] | ""; const char* typ = a["type"] | "";
        if (*man || *typ) snprintf(r.typeName, sizeof(r.typeName), "%s %s", man, typ);
      }
    }
  }
}

// ---- logo decode (pics.avs.io PNG -> RGB565, transparent -> black) ----
static int logoCB(PNGDRAW* d) {
  if (!s_logo || d->y >= LOGO_H) return 1;
  static uint16_t line[LOGO_W];
  int w = d->iWidth > LOGO_W ? LOGO_W : d->iWidth;
  s_png->getLineAsRGB565(d, line, PNG_RGB565_LITTLE_ENDIAN, 0x00000000);
  memcpy(s_logo + d->y * LOGO_W, line, (size_t)w * 2);
  return 1;
}
static void fetchLogo(const char* iata) {
  if (!s_logo || !s_png) return;
  char url[80]; snprintf(url, sizeof(url), "https://pics.avs.io/%d/%d/%s.png", LOGO_W, LOGO_H, iata);
  WiFiClientSecure cli; cli.setInsecure();
  HTTPClient http; http.setTimeout(8000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(cli, url)) return;
  int code = http.GET();
  if (code != 200) { http.end(); return; }
  int len = http.getSize();
  if (len <= 0 || len > 60000) { http.end(); return; }
  uint8_t* buf = (uint8_t*) malloc(len);
  if (!buf) { http.end(); return; }
  int got = http.getStream().readBytes((char*)buf, len);
  http.end();
  if (got == len) {
    memset(s_logo, 0, (size_t)LOGO_W * LOGO_H * 2);
    if (s_png->openRAM(buf, len, logoCB) == PNG_SUCCESS) {
      s_png->decode(nullptr, 0); s_png->close();
      strlcpy(s_logoIata, iata, sizeof(s_logoIata));
      s_logoReady = true;
      Serial.printf("[route] logo %s ok\n", iata);
    }
  }
  free(buf);
}

// ---- background task: one lookup / logo fetch at a time ----
static void routeTask(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(800));
    if (WiFi.status() != WL_CONNECTED) continue;
    if (s_reqCall[0]) {
      RouteInfo r = {};                       // build off-cache, then commit
      strlcpy(r.callsign, s_reqCall, sizeof(r.callsign));
      char hex[8]; strlcpy(hex, s_reqHex, sizeof(hex));
      srcAirlabs(r); srcAeroApi(r); srcFr24(r); srcAdsbdb(r, hex);
      r.valid = true; r.ts = millis();
      s_ri[s_riNext] = r; s_riNext = (s_riNext + 1) % RI_MAX;
      Serial.printf("[route] %s: %s %s>%s (%s)\n", r.callsign,
                    r.airline[0]?r.airline:"?", r.orig[0]?r.orig:"?",
                    r.dest[0]?r.dest:"?", r.typeName[0]?r.typeName:"?");
      s_reqCall[0] = 0;
    }
    if (s_logoReq[0] && strcmp(s_logoReq, s_logoIata)) { fetchLogo(s_logoReq); s_logoReq[0] = 0; }
  }
}

void routeBegin() {
  s_logo = (uint16_t*) ps_malloc((size_t)LOGO_W * LOGO_H * 2);
  void* pm = ps_malloc(sizeof(PNG));
  if (pm) s_png = new (pm) PNG();
  xTaskCreatePinnedToCore(routeTask, "route", 12288, nullptr, 1, nullptr, 0);
}

const RouteInfo* routeFor(const char* callsign, const char* hex) {
  if (!callsign || !callsign[0]) return nullptr;
  for (int i = 0; i < RI_MAX; i++)
    if (s_ri[i].valid && !strcmp(s_ri[i].callsign, callsign)) return &s_ri[i];
  if (!s_reqCall[0]) {                        // queue (single pending slot)
    strlcpy(s_reqCall, callsign, sizeof(s_reqCall));
    strlcpy(s_reqHex, hex ? hex : "", sizeof(s_reqHex));
  }
  return nullptr;
}

const uint16_t* logoFor(const char* alIata, int& w, int& h) {
  w = LOGO_W; h = LOGO_H;
  if (!alIata || !alIata[0] || !s_logo) return nullptr;
  if (s_logoReady && !strcmp(alIata, s_logoIata)) return s_logo;
  if (!s_logoReq[0]) strlcpy(s_logoReq, alIata, sizeof(s_logoReq));   // queue fetch
  return nullptr;
}
