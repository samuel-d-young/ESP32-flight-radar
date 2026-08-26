// flight_deck.ino — Flight Deck modular firmware (main). WORKING build: real
// ADS-B fetch (data_adsb.cpp), fetched in a background task like the original
// radar so rendering never blocks on TLS.
//
// One image runs on every module; behaviour is set by cfg.modeId + board profile.
// Board/build settings (match the radar build): ESP32-S3, PSRAM: OPI, Flash 16MB
// QIO, USB-CDC On Boot: Enabled.  Libraries: ArduinoJson (same as the original
// sketch). Arduino_GFX only if ACTIVE_BOARD != 1.
//
// >>> BEFORE FLASHING: set WIFI_SSID / WIFI_PASS in build_config.h <<<
#include <WiFi.h>
#include <time.h>
#include <PNGdec.h>     // REQUIRED for map tiles + RainViewer weather. Install
                        // "PNGdec" (by Larry Bank / bitbank2) via Library
                        // Manager. Also forces the Arduino builder to add the
                        // library path so maptiles.cpp's __has_include finds it.
#include "build_config.h"
#include "config.h"
#include "board_profiles.h"
#include "canvas.h"
#include "mode.h"
#include "aircraft.h"
#include "net_mesh.h"
#include "data_adsb.h"
#include "portal.h"
#include "maptiles.h"
#include "data_route.h"
#include "data_weather.h"
#include "wifi_setup.h"
#include "touch_input.h"
#include "led_status.h"
#include <Wire.h>
#include "I2C_Driver.h"    // I2C pins for the boot-time board probe
#include "TCA9554PWR.h"    // TCA9554_ADDRESS

extern bool st77916TouchRead(TouchEvent&);   // board_st77916.cpp
extern char fetchStatus[48];                 // data_adsb.cpp
extern bool demoActive();                    // data_adsb.cpp
extern bool g_forceDemo;                     // data_adsb.cpp
extern void Set_Backlight(uint8_t);          // Display_ST77916.cpp (0..100)

// apply brightness + optional night auto-dim to the backlight
static void applyBrightness() {
  if (cfg.boardProfile != 1) return;   // PWM backlight only on the ST77916 unit
  uint8_t b = cfg.brightness;
  if (cfg.nightDim) {
    time_t nowt = time(nullptr);
    if (nowt > 100000) {
      time_t loc = nowt + (time_t)cfg.utcOffMin * 60;
      struct tm t; gmtime_r(&loc, &t); int hr = t.tm_hour;
      bool night = (cfg.nightStart < cfg.nightEnd)
                 ? (hr >= cfg.nightStart && hr < cfg.nightEnd)
                 : (hr >= cfg.nightStart || hr < cfg.nightEnd);
      if (night) b = cfg.nightBright;
    }
  }
  Set_Backlight(b);
}

static Aircraft  g_hubAc[MAX_AC];
static Fleet     g_hubFleet { g_hubAc, 0, 0, 0, 0 };
static uint32_t  g_lastDraw = 0;

// ---- background fetch task (keeps TLS off the render loop) ----
static SemaphoreHandle_t g_fleetMux;
static volatile bool     g_fleetFresh = false;

static void fetchTask(void*) {
  static Aircraft taskAc[MAX_AC];
  static Fleet    taskFleet { taskAc, 0, 0, 0, 0 };
  for (;;) {
    if (meshIsHub() && (demoActive() || WiFi.status() == WL_CONNECTED)) {
      hubFetch(taskFleet);                       // blocking (up to ~20 s TLS); demo is instant
      // status LED: cyan blip on a good fetch, amber blip on a failure
      ledEvent((demoActive() || strncmp(fetchStatus, "OK", 2) == 0) ? LED_EV_DATA
                                                                : LED_EV_ERROR);
      if (xSemaphoreTake(g_fleetMux, portMAX_DELAY) == pdTRUE) {
        memcpy(g_hubAc, taskAc, sizeof(Aircraft) * taskFleet.count);
        g_hubFleet.count   = taskFleet.count;
        g_hubFleet.homeLat = taskFleet.homeLat;
        g_hubFleet.homeLon = taskFleet.homeLon;
        g_hubFleet.epoch   = taskFleet.epoch;
        g_fleetFresh = true;
        xSemaphoreGive(g_fleetMux);
      }
    }
    // OpenSky has a daily credit quota (~400 anonymous / ~4000 with an API
    // client); the default 20 s cadence would burn either well before midnight.
    // Clamp the interval for OpenSky so it lasts the whole day; other sources
    // (adsb.lol etc.) have no quota and use cfg.fetchSec as-is.
    uint32_t sec = cfg.fetchSec;
    if (cfg.source == 3 && !demoActive()) {
      uint32_t osMin = cfg.osId[0] ? 30 : 300;   // authed: ~2900/day, anon: ~290/day
      if (sec < osMin) sec = osMin;
    }
    vTaskDelay(pdMS_TO_TICKS(demoActive() ? 250 : sec * 1000));   // ~4 Hz in demo for smooth motion
  }
}

static void wifiConnect() {
  // first-boot credential injection from build_config.h
  if (!cfg.ssid[0] && WIFI_SSID[0]) {
    strlcpy(cfg.ssid, WIFI_SSID, sizeof(cfg.ssid));
    strlcpy(cfg.pass, WIFI_PASS, sizeof(cfg.pass));
    saveConfig();
  }
  if (!cfg.osId[0] && OPENSKY_ID[0]) {
    strlcpy(cfg.osId,     OPENSKY_ID,     sizeof(cfg.osId));
    strlcpy(cfg.osSecret, OPENSKY_SECRET, sizeof(cfg.osSecret));
    saveConfig();
  }
  if (cfg.ssid[0]) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(cfg.hostname);    // must precede begin(); ignored once joined
    WiFi.begin(cfg.ssid, cfg.pass);
    WiFi.setSleep(false);              // modem power-save silently drops multicast (mesh!) and lags joins
    WiFi.setAutoReconnect(true);       // rejoin on its own if the router hiccups
    for (int i = 0; i < 200 && WiFi.status() != WL_CONNECTED; i++) {
      delay(50); ledLoop();                     // keep the boot glow breathing
    }
  }
  // first boot (no creds) or a failed join: open the SoftAP setup portal.
  // (Blocks and reboots once the user saves a network.) To always force setup on
  // a fresh device, clear WIFI_SSID/WIFI_PASS in build_config.h.
  if (WiFi.status() != WL_CONNECTED) {
    if (wifiSetupRun(canvas)) g_forceDemo = true;   // user chose (or auto) demo on no-wifi boot
  }
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");   // UTC; modes add offset
  if (cfg.autoLocate && !demoActive()) ipLocate();     // set home from IP (city-level)
}

void setup() {
  Serial.begin(115200);
  loadConfig();
  ledBegin();                               // boot glow on the onboard WS2812
  // Board auto-detect: the integrated 1.85" ST77916 unit carries a TCA9554
  // IO expander at I2C 0x20. If it ACKs, this is that board no matter what
  // ACTIVE_BOARD says - so the same image flashes to the original unit and
  // the dev-board satellites without editing build_config.h every time.
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.beginTransmission(TCA9554_ADDRESS);
  bool isST77916Unit = (Wire.endTransmission() == 0);
  Wire.end();
  // A panel picked in the portal (Settings > Display type) wins over both the
  // probe and ACTIVE_BOARD -- that is the only way to drive a board the probe
  // cannot identify without reflashing. -1 keeps the automatic behaviour.
  const char* boardSrc;
  if (cfg.boardOverride >= 0 && cfg.boardOverride < N_BOARD_PROFILES) {
    cfg.boardProfile = (uint8_t)cfg.boardOverride;  boardSrc = "portal override";
  } else {
    cfg.boardProfile = isST77916Unit ? 1 : ACTIVE_BOARD;
    boardSrc = isST77916Unit ? "auto-detected ST77916 unit" : "ACTIVE_BOARD";
  }
  Serial.printf("[deck] board profile %u %s (%s)\r\n", (unsigned)cfg.boardProfile,
                BOARD_PROFILES[cfg.boardProfile].name, boardSrc);
  canvas.begin(BOARD_PROFILES[cfg.boardProfile]);
  canvas.fillScreen(0x0000);
  canvas.textC(canvas.cx(), canvas.cy() - 8, "FLIGHT DECK", 0x07E0, 2);
  canvas.textC(canvas.cx(), canvas.cy() + 16, "connecting...", 0x7BEF, 1);
  canvas.flush();

  wifiConnect();

  // show the device's IP for 10 s so you know where to reach the portal
  if (WiFi.status() == WL_CONNECTED) {
    canvas.fillScreen(0x0000);
    canvas.textC(canvas.cx(), canvas.cy() - 24, "FLIGHT DECK", 0x07E0, 2);
    canvas.textC(canvas.cx(), canvas.cy() + 4,  "portal at", 0x7BEF, 1);
    canvas.textC(canvas.cx(), canvas.cy() + 20, WiFi.localIP().toString().c_str(), 0xFFFF, 2);
    canvas.flush();
    for (int i = 0; i < 200; i++) { delay(50); ledLoop(); }   // 10 s, LED alive
  }

  registerAllModes();
  setActiveMode(cfg.modeId, canvas);
  meshBegin();
  portalBegin();
  mapBegin(canvas.w, canvas.h);   // buffers sized to THIS panel (no-op without PNGdec)
  routeBegin();          // flight enrichment lookups (airline/route/logo)
  wxDataBegin();         // Open-Meteo conditions + forecast (weather page)
  applyBrightness();

  g_fleetMux = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(fetchTask, "fetch", 16384, nullptr, 1, nullptr, 0);

  ledBootDone();                            // LED switches to live status patterns

  Serial.printf("[deck] up. mode=%s wifi=%s ip=%s\r\n", cfg.modeId,
                WiFi.status()==WL_CONNECTED ? "OK" : "OFFLINE",
                WiFi.localIP().toString().c_str());
}

void loop() {
  meshLoop();
  portalLoop();
  ledLoop();

  uint32_t now = millis();

  // re-apply brightness / night auto-dim periodically
  static uint32_t lastBright = 0;
  if (now - lastBright > 5000) { lastBright = now; applyBrightness(); }

  // publish freshly fetched fleet to the mesh (hub only)
  if (g_fleetFresh && xSemaphoreTake(g_fleetMux, 0) == pdTRUE) {
    g_fleetFresh = false;
    meshPublishFleet(g_hubFleet);
    xSemaphoreGive(g_fleetMux);
  }

  // render the active mode ~20 fps from the latest fleet (own or received)
  if (now - g_lastDraw > 50) {
    g_lastDraw = now;
    const Mode* m = activeMode();
    if (m && m->render) m->render(canvas, meshFleet());
    // offline banner so a misconfigured build is obvious
    if (WiFi.status() != WL_CONNECTED && !demoActive())
      canvas.textC(canvas.cx(), canvas.h - 24, "OFFLINE - set wifi", 0xF800, 1);
    canvas.flush();
  }

  // touch -> gestures. Swipe L/R cycles modes, swipe U/D bumps brightness,
  // everything else (tap/double-tap/hold/drag/zoom) goes to the active mode.
  if ((cfg.boardProfile == 0 || cfg.boardProfile == 1) && cfg.touchOn) {
    TouchEvent te;
    while (touchPollGesture(te)) {
      if (te.type == TE_SWIPE_L || te.type == TE_SWIPE_R) {
        int dir = (te.type == TE_SWIPE_L) ? 1 : -1;
        int cur = 0;
        for (int i = 0; i < modeCount(); i++) if (modeAt(i) == activeMode()) { cur = i; break; }
        setActiveMode(modeAt((cur + modeCount() + dir) % modeCount())->id, canvas);
        saveConfig();
      } else if (te.type == TE_SWIPE_U || te.type == TE_SWIPE_D) {
        int b = (int)cfg.brightness + (te.type == TE_SWIPE_U ? 20 : -20);
        cfg.brightness = b > 100 ? 100 : (b < 10 ? 10 : b);
        applyBrightness(); saveConfig();
      } else {
        const Mode* m = activeMode();
        if (m && m->onTouch) m->onTouch(canvas, te);
      }
      g_lastDraw = 0;                              // redraw promptly after input
    }
  }
}
