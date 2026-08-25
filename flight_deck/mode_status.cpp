// mode_status.cpp — the SYSTEM STATUS page from the original sketch, as a mode.
// Module name, role (hub/satellite), WiFi/IP/RSSI, source, range, aircraft count,
// theme, heap and uptime — plus an on-device MODULES panel: every mesh peer is
// listed as a touch row; tapping one cycles its mode via its HTTP API, so the
// hub screen can drive the whole fleet without opening the web portal.
#include "mode.h"
#include "config.h"
#include "common.h"
#include "themes.h"
#include "net_mesh.h"
#include "layout.h"
#include <WiFi.h>
#include <HTTPClient.h>

#ifndef FW_VERSION
#define FW_VERSION "1.0"
#endif
extern char fetchStatus[48];   // data_adsb.cpp

// ---- module rows (self + peers) for render + touch hit-testing ----
static const int ROW_MAX = 8;
static int  s_rowY[ROW_MAX], s_rowH = 16, s_rowN = 0;
static int  s_rowPeer[ROW_MAX];         // -1 = self, else mesh peer index
static char s_msg[36] = "";             // transient "sent ..." feedback
static uint32_t s_msgUntil = 0;

// next mode id after `cur` in the local registry (same firmware everywhere)
static const char* nextModeId(const char* cur) {
  int n = modeCount(), at = 0;
  for (int i = 0; i < n; i++) if (!strcmp(modeAt(i)->id, cur)) { at = i; break; }
  return modeAt((at + 1) % n)->id;
}

static void status_render(Canvas& cv, const Fleet& f) {
  const int CXc = cv.cx();
  auto Y = [&](int y360){ return y360 * cv.h / 360; };
  cv.fillScreen(C_BLACK);

  int sx = leX(cv, LE_STATUS), sy = leY(cv, LE_STATUS), ss = leSz(LE_STATUS);
  cv.textC(sx, sy, "FLIGHT DECK", leColor(LE_STATUS, TH.accent), ss);
  char ln[48];
  snprintf(ln, sizeof(ln), "%s  v%s", cfg.moduleName, FW_VERSION);
  cv.textC(sx, sy + 8 + ss * 8, ln, TH.dim, 1);

  int y = sy + 28 + ss * 8, dy = Y(16) - Y(0);
  bool hub = meshIsHub();
  snprintf(ln, sizeof(ln), "Role: %s%s", hub ? "HUB" : "satellite",
           cfg.role==1 ? " (forced)" : cfg.role==2 ? " (forced)" : " (auto)");
  cv.textC(CXc, y, ln, hub ? TH.accent : C_WHITE, 1); y += dy;
  bool up = WiFi.status() == WL_CONNECTED;
  snprintf(ln, sizeof(ln), "WiFi: %s", up ? cfg.ssid : "OFFLINE");
  cv.textC(CXc, y, ln, up ? C_WHITE : C_ORANGE, 1); y += dy;
  snprintf(ln, sizeof(ln), "IP: %s", WiFi.localIP().toString().c_str()); cv.textC(CXc, y, ln, C_WHITE, 1); y += dy;
  snprintf(ln, sizeof(ln), "RSSI: %d dBm", WiFi.RSSI());                 cv.textC(CXc, y, ln, C_WHITE, 1); y += dy;
  snprintf(ln, sizeof(ln), "Range: %.0fnm  every %ds", cfg.rangeNm, cfg.fetchSec); cv.textC(CXc, y, ln, C_WHITE, 1); y += dy;
  snprintf(ln, sizeof(ln), "Aircraft: %d", f.count);                    cv.textC(CXc, y, ln, C_WHITE, 1); y += dy;
  snprintf(ln, sizeof(ln), "Fetch: %s", fetchStatus);                   cv.textC(CXc, y, ln, TH.accent, 1); y += dy;
  snprintf(ln, sizeof(ln), "Heap: %uk  Up: %lum", (unsigned)(ESP.getFreeHeap()/1024), millis()/60000);
  cv.textC(CXc, y, ln, C_WHITE, 1); y += dy;

  // ---- MODULES control panel: tap a row to cycle that module's mode ----
  y += dy / 2;
  cv.textC(CXc, y, "MODULES  (tap = next mode)", TH.dim, 1); y += dy;
  s_rowN = 0; s_rowH = dy;
  const char* selfNm = cfg.moduleName[0] ? cfg.moduleName : "this module";
  for (int i = -1; i < meshPeerCount() && s_rowN < ROW_MAX; i++) {
    if (y > cv.h - 14) break;
    char nm[26]; const char* md; bool hubRow;
    if (i < 0) { strlcpy(nm, selfNm, sizeof(nm)); md = cfg.modeId; hubRow = hub; }
    else { const MeshPeer* p = meshPeerAt(i);
           strlcpy(nm, p->name[0] ? p->name : "module", sizeof(nm)); md = p->mode; hubRow = (p->role == 1); }
    snprintf(ln, sizeof(ln), "%s%s > %s%s", hubRow ? "*" : "", nm, md, i < 0 ? " (this)" : "");
    cv.textC(CXc, y, ln, i < 0 ? TH.accent : C_WHITE, 1);
    s_rowY[s_rowN] = y; s_rowPeer[s_rowN] = i; s_rowN++;
    y += dy;
  }
  if (s_msg[0] && millis() < s_msgUntil) cv.textC(CXc, cv.h - 12, s_msg, C_YELLOW, 1);
}

// tap a module row: self switches locally, peers get GET /api/mode?id=<next>
static void status_touch(Canvas& cv, const TouchEvent& e) {
  if (e.type != TE_TAP) return;
  for (int r = 0; r < s_rowN; r++) {
    if (e.y < s_rowY[r] - s_rowH/2 || e.y >= s_rowY[r] + s_rowH/2) continue;
    if (s_rowPeer[r] < 0) {                          // self: switch right here
      setActiveMode(nextModeId(cfg.modeId), cv);
      saveConfig();
      return;
    }
    const MeshPeer* p = meshPeerAt(s_rowPeer[r]);    // peer: poke its REST API
    if (!p) return;
    const char* next = nextModeId(p->mode);
    char url[80];
    snprintf(url, sizeof(url), "http://%d.%d.%d.%d/api/mode?id=%s",
             p->ip[0], p->ip[1], p->ip[2], p->ip[3], next);
    WiFiClient c; HTTPClient http;
    http.setTimeout(1500);                           // quick: this runs on a tap
    bool ok = http.begin(c, url) && http.GET() == 200;
    http.end();
    snprintf(s_msg, sizeof(s_msg), ok ? "%s > %s" : "%s unreachable",
             p->name[0] ? p->name : "module", next);
    s_msgUntil = millis() + 2500;
    return;
  }
}

const Mode MODE_STATUS = { "status", "System status", 0, nullptr, status_render, status_touch };
void register_mode_status() { registerMode(&MODE_STATUS); }
