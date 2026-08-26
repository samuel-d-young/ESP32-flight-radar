// config.cpp — LittleFS persistence for the global+module config.
#include "config.h"
#include "board_profiles.h"
#include <LittleFS.h>
#include <string.h>

Config cfg;
static const char* PATH = "/flightdeck.cfg";

void sanitizeConfig() {
  if (cfg.rangeNm < 5)   cfg.rangeNm = 5;
  if (cfg.rangeNm > 500) cfg.rangeNm = 500;
  if (cfg.fetchSec < 5)  cfg.fetchSec = 5;
  if (cfg.fetchSec > 120)cfg.fetchSec = 120;
  if (cfg.source > 3)    cfg.source = 3;
  if (cfg.theme  > 4)    cfg.theme  = 0;
  // both index BOARD_PROFILES[] -- clamp to its real length, since the panel
  // can now be picked from the portal (an out-of-range row read past the array)
  if (cfg.boardProfile >= N_BOARD_PROFILES) cfg.boardProfile = 0;
  if (cfg.boardOverride < -1 || cfg.boardOverride >= N_BOARD_PROFILES) cfg.boardOverride = -1;
  if (cfg.role   > 2)    cfg.role   = 0;      // 0 auto / 1 hub / 2 satellite
  if (cfg.rings < 2)     cfg.rings  = 2;
  if (cfg.rings > 4)     cfg.rings  = 4;
  if (cfg.blip  < 3)     cfg.blip   = 3;
  if (cfg.blip  > 7)     cfg.blip   = 7;
  if (cfg.sweepStep < 2) cfg.sweepStep = 2;
  if (cfg.sweepStep > 45)cfg.sweepStep = 45;
  if (cfg.bannerRows > 3)cfg.bannerRows = 3;
  if (cfg.labelMode > 2) cfg.labelMode = 1;
  if (cfg.colorMode > 3) cfg.colorMode = 0;
  cfg.rotDeg = (cfg.rotDeg / 90) * 90; if (cfg.rotDeg > 270) cfg.rotDeg = 0;
  if (cfg.alertNew > 1)  cfg.alertNew = 0;
  if (cfg.pathMode > 3)  cfg.pathMode = 1;
  if (cfg.brightness < 10)  cfg.brightness = 10;
  if (cfg.brightness > 100) cfg.brightness = 100;
  if (cfg.nightStart > 23)  cfg.nightStart = 22;
  if (cfg.nightEnd   > 23)  cfg.nightEnd   = 7;
  if (cfg.nightBright > 100) cfg.nightBright = 100;
  if (cfg.wxSource > 1)  cfg.wxSource = 0;
  if (cfg.wxColor > 8)   cfg.wxColor = 4;
  if (cfg.wxLat < -90 || cfg.wxLat > 90)    cfg.wxLat = cfg.lat;
  if (cfg.wxLon < -180 || cfg.wxLon > 180)  cfg.wxLon = cfg.lon;
  if (cfg.wxSpeedMs < 150)  cfg.wxSpeedMs = 150;
  if (cfg.wxSpeedMs > 3000) cfg.wxSpeedMs = 3000;
  if (cfg.wxOpacity > 2)    cfg.wxOpacity = 1;
  if (cfg.lineGap > 12)     cfg.lineGap = 2;
  if (cfg.mapFocus > 2)  cfg.mapFocus = 0;
  if (cfg.depSource > 1) cfg.depSource = 0;
  if (cfg.depRows < 1)   cfg.depRows = 1;
  if (cfg.depRows > 12)  cfg.depRows = 12;
  if (cfg.mapStyle > 3)  cfg.mapStyle = 0;
  for (int i = 0; i < LE_COUNT; i++) {
    if (cfg.layout[i].x > 100) cfg.layout[i].x = 50;
    if (cfg.layout[i].y > 100) cfg.layout[i].y = 50;
    if (cfg.layout[i].size < 1) cfg.layout[i].size = 1;
    if (cfg.layout[i].size > 5) cfg.layout[i].size = 5;
    if (cfg.layout[i].on > 1)   cfg.layout[i].on = 1;
    if (cfg.layout[i].col > 8)  cfg.layout[i].col = 0;
  }
  cfg.modeId[sizeof(cfg.modeId)-1] = 0;
  cfg.moduleName[sizeof(cfg.moduleName)-1] = 0;
  cfg.hostname[sizeof(cfg.hostname)-1] = 0;
  cfg.metarIcao[sizeof(cfg.metarIcao)-1] = 0;
  cfg.depAirport[sizeof(cfg.depAirport)-1] = 0;
}

// WiFi creds live in their own fixed-format file so they survive firmware
// updates that change struct Config (which invalidates /flightdeck.cfg).
static const char* WPATH = "/wifi.cfg";
static void saveWifi() {
  File f = LittleFS.open(WPATH, "w");
  if (!f) return;
  f.write((const uint8_t*)cfg.ssid, sizeof(cfg.ssid));
  f.write((const uint8_t*)cfg.pass, sizeof(cfg.pass));
  f.close();
}
static void loadWifi() {
  File f = LittleFS.open(WPATH, "r");
  if (!f) return;
  char ss[sizeof(cfg.ssid)], pp[sizeof(cfg.pass)];
  if (f.size() == sizeof(ss) + sizeof(pp) &&
      f.read((uint8_t*)ss, sizeof(ss)) == sizeof(ss) &&
      f.read((uint8_t*)pp, sizeof(pp)) == sizeof(pp)) {
    ss[sizeof(ss)-1] = 0; pp[sizeof(pp)-1] = 0;
    if (ss[0]) { memcpy(cfg.ssid, ss, sizeof(ss)); memcpy(cfg.pass, pp, sizeof(pp)); }
  }
  f.close();
}

// API keys sidecar (OpenSky, AirLabs, AeroAPI, FR24) — survives firmware updates
static const char* KPATH = "/keys.cfg";
static void saveKeys() {
  File f = LittleFS.open(KPATH, "w");
  if (!f) return;
  f.write((const uint8_t*)cfg.osId,     sizeof(cfg.osId));
  f.write((const uint8_t*)cfg.osSecret, sizeof(cfg.osSecret));
  f.write((const uint8_t*)cfg.alKey,    sizeof(cfg.alKey));
  f.write((const uint8_t*)cfg.faKey,    sizeof(cfg.faKey));
  f.write((const uint8_t*)cfg.frKey,    sizeof(cfg.frKey));
  f.close();
}
static void loadKeys() {
  const size_t want = sizeof(cfg.osId) + sizeof(cfg.osSecret) + sizeof(cfg.alKey)
                    + sizeof(cfg.faKey) + sizeof(cfg.frKey);
  File f = LittleFS.open(KPATH, "r");
  if (!f) return;
  if ((size_t)f.size() == want) {
    f.read((uint8_t*)cfg.osId,     sizeof(cfg.osId));
    f.read((uint8_t*)cfg.osSecret, sizeof(cfg.osSecret));
    f.read((uint8_t*)cfg.alKey,    sizeof(cfg.alKey));
    f.read((uint8_t*)cfg.faKey,    sizeof(cfg.faKey));
    f.read((uint8_t*)cfg.frKey,    sizeof(cfg.frKey));
    cfg.osId[sizeof(cfg.osId)-1] = 0;       cfg.osSecret[sizeof(cfg.osSecret)-1] = 0;
    cfg.alKey[sizeof(cfg.alKey)-1] = 0;     cfg.faKey[sizeof(cfg.faKey)-1] = 0;
    cfg.frKey[sizeof(cfg.frKey)-1] = 0;
  }
  f.close();
}

// home location (+ range) sidecar — survives firmware updates like WiFi does
static const char* HPATH = "/home.cfg";
static void saveHome() {
  File f = LittleFS.open(HPATH, "w");
  if (!f) return;
  float v[3] = { cfg.lat, cfg.lon, cfg.rangeNm };
  f.write((const uint8_t*)v, sizeof(v));
  f.close();
}
static void loadHome() {
  File f = LittleFS.open(HPATH, "r");
  if (!f) return;
  float v[3];
  if (f.size() == sizeof(v) && f.read((uint8_t*)v, sizeof(v)) == sizeof(v)) {
    cfg.lat = v[0]; cfg.lon = v[1]; cfg.rangeNm = v[2];
  }
  f.close();
}

// element layout also gets its own file (count + element size header) so a
// firmware update that resets /flightdeck.cfg doesn't lose your screen layout
static const char* LPATH = "/layout.cfg";
static void saveLayout() {
  File f = LittleFS.open(LPATH, "w");
  if (!f) return;
  uint16_t hdr[2] = { LE_COUNT, sizeof(LayoutElem) };
  f.write((const uint8_t*)hdr, sizeof(hdr));
  f.write((const uint8_t*)cfg.layout, sizeof(cfg.layout));
  f.close();
}
static void loadLayout() {
  File f = LittleFS.open(LPATH, "r");
  if (!f) return;
  uint16_t hdr[2] = {0, 0};
  if (f.read((uint8_t*)hdr, sizeof(hdr)) == sizeof(hdr) &&
      hdr[1] == sizeof(LayoutElem) && hdr[0] > 0) {
    int n = hdr[0] < LE_COUNT ? hdr[0] : LE_COUNT;   // tolerate old/new element counts
    f.read((uint8_t*)cfg.layout, (size_t)n * sizeof(LayoutElem));
  }
  f.close();
}

// one-time reset of the saved home to the Heathmont (Melbourne) default.
// Clears a stale stored location so the default is Heathmont. Runs once per
// device (new marker); later manual location changes still persist.
static void resetHomeToMelbourneOnce() {
  const char* MARK = "/home_hm.done";
  if (LittleFS.exists(MARK)) return;
  cfg.lat = -37.8330f; cfg.lon = 145.2380f; cfg.rangeNm = 25.0f;
  File m = LittleFS.open(MARK, "w"); if (m) { uint8_t one = 1; m.write(one); m.close(); }
  saveHome();                                   // update the /home.cfg sidecar
  File f = LittleFS.open(PATH, "w");            // and the main struct file
  if (f) { f.write((const uint8_t*)&cfg, sizeof(Config)); f.close(); }
}

// Every module flashes the same image, so the compiled-in defaults are identical
// on every board: two modules both claim "flightdeck", which collides on mDNS
// (ESPmDNS does no conflict resolution, so one of them becomes unreachable by
// name) and in the router's DHCP client list. Give each board a stable
// MAC-derived suffix on first boot. Idempotent -- once suffixed the name no
// longer matches the default, so a name the user set in the portal is kept.
static void uniquifyNames() {
  uint64_t mac = ESP.getEfuseMac();          // efuse base MAC; no WiFi init needed
  unsigned a = (unsigned)((mac >> 24) & 0xFF),
           b = (unsigned)((mac >> 32) & 0xFF),
           c = (unsigned)((mac >> 40) & 0xFF);   // = last 3 octets of the STA MAC
  if (!strcmp(cfg.hostname, "flightdeck"))
    snprintf(cfg.hostname, sizeof(cfg.hostname), "flightdeck-%02x%02x%02x", a, b, c);
  if (!strcmp(cfg.moduleName, "flightdeck"))
    snprintf(cfg.moduleName, sizeof(cfg.moduleName), "flightdeck-%02x%02x%02x", a, b, c);
}

void loadConfig() {
  if (!LittleFS.begin(true)) return;
  bool ok = false;
  File f = LittleFS.open(PATH, "r");
  if (f && f.size() == sizeof(Config)) { f.read((uint8_t*)&cfg, sizeof(Config)); ok = true; }
  if (f) f.close();
  if (!ok) {                      // main cfg reset by a firmware update?
    loadWifi();                   //   keep WiFi credentials
    loadLayout();                 //   keep the screen layout
    loadHome();                   //   keep home location + range
    loadKeys();                   //   keep API keys (OpenSky/AirLabs/FA/FR24)
  } else if (!cfg.ssid[0]) loadWifi();
  sanitizeConfig();
  uniquifyNames();
  resetHomeToMelbourneOnce();
}

void saveConfig() {
  sanitizeConfig();
  File f = LittleFS.open(PATH, "w");
  if (!f) return;
  f.write((const uint8_t*)&cfg, sizeof(Config));
  f.close();
  saveWifi();                     // fixed-format copies that survive struct changes
  saveLayout();
  saveHome();
  saveKeys();
}
