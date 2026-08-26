// config.h — global + per-module settings. Extends the original struct Config
// (flight_radar_eosnow.ino lines 89-133) with the Module 7 §3 fields.
// Per-module fields stay local; the rest is the shared global config the hub
// distributes.
#pragma once
#include <Arduino.h>

// ---- on-screen layout (drag-and-drop editor) ----
// Each positionable element: x,y as percent of the screen (0..100), size = a
// scale (text size / element scale 1..5), on = visible. Edited in the portal.
enum { LE_RADAR_BANNER = 0, LE_RADAR_CLOCK, LE_RADAR_TITLE, LE_RADAR_COMPASS,
       LE_CLOSEST, LE_DEP, LE_STATUS, LE_ZULU_TIME, LE_ZULU_METAR, LE_WX_BANNER,
       // appended (keep earlier indices stable):
       LE_RADAR_COUNT, LE_RADAR_DATE, LE_RADAR_RANGE, LE_CLOSEST_DIAL, LE_ZULU_DATE, LE_WX_OBS,
       // individual ADS-B fields on the Closest page (one per acfields.h AF_*):
       LE_CLOSEST_AF0,   // + AF_CALL..AF_CAT (10 consecutive slots)
       // weather page conditions + forecast (Open-Meteo):
       LE_WX_TEMP = LE_CLOSEST_AF0 + 10,   // current temperature + condition
       LE_WX_FEEL, LE_WX_HUM, LE_WX_WIND, LE_WX_PRES,
       LE_WX_TMRW, LE_WX_D3,               // tomorrow / day-after forecast
       LE_WX_HOURS,                        // hourly temp strip (+3/+6/+9/+12 h)
       LE_WX_SUN, LE_WX_UV,                // sunrise/sunset, UV index
       LE_DET_LIVE, LE_DET_PROG,           // flight detail: LIVE/ETR + progress bar
       LE_COUNT };
#define LE_CLOSEST_AF(fld) (LE_CLOSEST_AF0 + (fld))
// col: 0 = mode default, then 1 white, 2 accent, 3 dim, 4 yellow, 5 orange,
// 6 red, 7 cyan, 8 green (leColor() in layout.h maps these to RGB565)
struct LayoutElem { uint8_t x, y, size, on; uint8_t col = 0; };

struct Config {
  // ---- shared/global (hub-distributed) ----
  float    lat = -37.8330, lon = 145.2380;   // home (Heathmont, Melbourne default)
  float    rangeNm = 25.0;
  uint8_t  source = 0;          // 0 adsb.lol (keyless, default),1 adsb.fi,2 airplanes.live,3 OpenSky
  uint16_t fetchSec = 20;       // 5..120
  uint8_t  units = 0;           // 0 nm,1 km,2 mi
  uint8_t  theme = 0;           // 0 green,1 amber,2 ice,3 mono,4 night-red
  uint8_t  brightness = 90;
  bool     touchOn = true;      // touchscreen input (swipe/tap/pan) on/off
  bool     predict = true;      // dead-reckon between updates
  int      altMin = 0, altMax = 60000;
  int16_t  utcOffMin = 600;     // minutes from UTC (Melbourne +10)
  char     osId[48] = "", osSecret[80] = "";   // OpenSky creds
  // flight-data enrichment services (airline / route cities / type / logos);
  // all optional — blank keys fall back to the free adsbdb.com lookup
  char     alKey[48] = "";      // AirLabs api_key      (airlabs.co/signup)
  char     faKey[72] = "";      // FlightAware AeroAPI  (x-apikey)
  char     frKey[96] = "";      // Flightradar24 API    (Bearer token)
  char     ssid[64] = "", pass[64] = "";

  // ---- radar look (shared, ported from the original sketch) ----
  uint8_t  labelMode   = 2;     // 0 off, 1 callsign, 2 callsign+speed+alt+dest
  uint8_t  colorMode   = 0;     // 0 altitude, 1 unique/plane, 2 theme, 3 size
  uint8_t  bannerRows  = 2;     // 0..3 traffic rows in the radar banner
  uint8_t  rings       = 3;     // range rings 2..4
  uint8_t  blip        = 5;     // blip radius px (3/5/7)
  uint8_t  sweepStep   = 12;    // sweep speed: 6 slow / 12 normal / 24 fast
  uint16_t rotDeg      = 0;     // screen rotation 0/90/180/270
  uint8_t  vectorMin   = 0;     // velocity leader vector minutes (0 off)
  bool     sweep       = true;  // rotating sweep line
  bool     sweepTrail  = true;  // fading afterglow behind the sweep
  bool     showMap     = true;  // world coastline underlay (vector)
  bool     mapTiles    = true;  // fetch CARTO/OSM map tiles as the radar/weather ground map
  uint8_t  mapStyle    = 0;     // 0 CARTO dark, 1 CARTO light, 2 OSM
  bool     showAirports= true;  // airport symbols + IATA codes
  bool     showClouds  = true;  // drifting cloud ambience on the radar map
  bool     arrows      = true;  // heading-arrow blips (needs track)
  bool     trails      = true;  // position-history dots + movement lines
  bool     ringLabels  = true;  // distance text on rings
  bool     compass     = true;  // N/E/S/W letters
  bool     degLabels   = false; // compass degree labels every 30
  bool     azimuth     = false; // faint azimuth grid every 45
  bool     clock       = true;  // NTP clock at top

  // ---- remaining original options ----
  bool     emerg       = true;  // highlight emergency squawks
  bool     proxAlert   = false; // conflict alert (<3nm & <1000ft apart)
  uint8_t  alertNew    = 0;     // new-contact alert: 0 off, 1 flash the rim
  uint8_t  pathMode    = 1;     // selected-plane path 0 off/1 line/2 dots/3 line+min (needs touch select)
  bool     fullPath    = false; // fetch full route since takeoff (needs select)
  bool     saveView    = true;  // remember pan/zoom (needs pan/zoom)
  bool     autoLocate  = false; // set home from IP geolocation at boot
  bool     demo        = false; // synthetic traffic when offline
  bool     demoOnNoWifi= true;  // auto-enter demo on boot if WiFi fails
  bool     nightDim    = false; // auto-dim the backlight at night
  uint8_t  nightStart  = 22, nightEnd = 7, nightBright = 15;
  char     hostname[32] = "flightdeck";   // mDNS name -> http://<name>.local
  bool     uiLight     = false;  // web portal palette: false = dark, true = light

  // ---- per-module (local, NOT synced) ----  Module 7 §3
  char     moduleName[24] = "flightdeck";
  char     modeId[16]     = "radar";   // active mode id
  uint8_t  role           = 0;         // 0 auto,1 force-hub,2 force-satellite
  uint8_t  boardProfile   = 0;         // index into BOARD_PROFILES[] (live, set at boot)
  int8_t   boardOverride  = -1;        // panel forced from the portal; -1 = auto-detect

  // ---- mode-specific settings ----
  // closest (M4) + departures (M6): ADS-B field bitmask (see acfields.h AF_*)
  // bit0 callsign,1 type,2 alt,3 speed,4 track,5 dist,6 bearing,7 route,8 squawk,9 category
  uint16_t closestFields  = 0x03FF;    // all fields by default
  uint16_t depFields      = 0x02EF;    // callsign,alt,speed,dist,route by default
  uint16_t closestLostSec = 60;
  // weather (M2)
  uint16_t wxRangeKm      = 512;       // 64/128/256/512/1024 — 512 shows whole systems
  bool     wxLoop         = true;      // loop past frames + nowcast
  uint8_t  wxSource       = 0;         // 0 RainViewer, 1 hub-grid
  bool     radarWx        = false;     // RainViewer rain overlay on the flight radar
  uint8_t  wxColor        = 4;         // RainViewer color scheme 0..8 (4 = TWC)
  bool     wxSmooth       = true;      // RainViewer smoothing (blur)
  bool     wxSnow         = true;      // RainViewer separate snow colors
  bool     wxCustomLoc    = false;     // weather scope has its own centre (not home)
  float    wxLat = -37.8136f, wxLon = 144.9631f;
  uint16_t wxSpeedMs      = 600;       // rain loop: ms per frame (latest holds 3x)
  uint8_t  wxOpacity      = 1;         // rain opacity: 0 solid, 1 75%, 2 50%
  uint8_t  lineGap        = 2;         // extra px between stacked text lines (0..12)
  bool     radarWxLoop    = false;     // animate the radar's rain overlay too
  bool     wxWarn         = true;      // severe-weather warning banner
  bool     wxObs          = true;      // temp/wind/QNH obs readout
  // 3D map (M3)
  uint8_t  mapFocus       = 0;         // 0 home, 1 follow-closest, 2 auto-fit
  uint8_t  mapLabels      = 6;         // max callsign labels drawn
  // zulu (M5)
  char     metarIcao[6]   = "";        // "" = auto-nearest airport
  bool     showLocal      = true;      // show local time under Zulu
  uint16_t metarRefreshMin= 12;        // METAR refresh minutes
  // departures (M6)
  uint8_t  depSource      = 0;         // 0 adsb-strip, 1 schedule-api
  char     depAirport[6]  = "YMML";
  uint16_t idleSec        = 30;
  uint8_t  depRows        = 9;         // rows on the board

  // ---- element layout (percent x,y / scale / visible) ----
  LayoutElem layout[LE_COUNT] = {
    { 50, 90, 2, 1 },   // LE_RADAR_BANNER  bottom-centre readout
    { 50,  5, 2, 1 },   // LE_RADAR_CLOCK   top-centre
    { 50, 46, 1, 0 },   // LE_RADAR_TITLE   (off by default)
    { 50, 50, 2, 1 },   // LE_RADAR_COMPASS ring letters
    { 50, 12, 3, 1 },   // LE_CLOSEST       callsign hero
    { 50,  8, 2, 1 },   // LE_DEP           departures title
    { 50, 14, 2, 1 },   // LE_STATUS        status block
    { 50, 42, 4, 1 },   // LE_ZULU_TIME     big Zulu clock
    { 50, 90, 1, 1 },   // LE_ZULU_METAR    METAR strip
    { 50,  4, 1, 1 },   // LE_WX_BANNER     weather banner
    { 50, 96, 1, 1 },   // LE_RADAR_COUNT   aircraft count
    { 22,  5, 1, 0 },   // LE_RADAR_DATE    date (off by default)
    { 80, 92, 1, 1 },   // LE_RADAR_RANGE   range label
    { 50, 82, 2, 1 },   // LE_CLOSEST_DIAL  bearing dial
    { 50, 66, 1, 1 },   // LE_ZULU_DATE     date under clock
    { 50, 96, 1, 1 },   // LE_WX_OBS        weather obs readout
    // Closest page: individual ADS-B fields (LE_CLOSEST_AF0 + AF_*)
    { 50, 30, 2, 0 },   // AF_CALL  callsign (off: hero already shows it)
    { 50, 35, 1, 0 },   // AF_TYPE  type     (off: hero already shows it)
    { 50, 40, 2, 0 },   // AF_ALT   altitude (off: rich detail layout shows it)
    { 50, 47, 2, 0 },   // AF_SPD   speed    (off: rich detail layout shows it)
    { 50, 68, 2, 0 },   // AF_TRK   track (off by default)
    { 50, 54, 2, 0 },   // AF_DST   distance (off: rich detail layout shows it)
    { 50, 68, 2, 0 },   // AF_BRG   bearing (off: dial shows it)
    { 50, 61, 2, 0 },   // AF_RTE   route    (off: rich detail layout shows it)
    { 50, 75, 2, 0 },   // AF_SQK   squawk (off by default)
    { 50, 75, 2, 0 },   // AF_CAT   category (off by default)
    // weather page conditions + forecast
    { 50, 15, 2, 1 },   // LE_WX_TEMP  current temp + condition
    { 50, 26, 1, 0 },   // LE_WX_FEEL  feels-like (off by default)
    { 22, 50, 1, 0 },   // LE_WX_HUM   humidity (off by default)
    { 78, 50, 1, 0 },   // LE_WX_WIND  wind (off by default)
    { 50, 88, 1, 0 },   // LE_WX_PRES  pressure (off by default)
    { 30, 78, 1, 1 },   // LE_WX_TMRW  tomorrow min/max + rain%
    { 70, 78, 1, 1 },   // LE_WX_D3    day-after min/max + rain%
    { 50, 64, 1, 1 },   // LE_WX_HOURS hourly temp strip
    { 50, 30, 1, 0 },   // LE_WX_SUN   sunrise/sunset (off by default)
    { 22, 64, 1, 0 },   // LE_WX_UV    UV index (off by default)
    { 50, 58, 1, 1 },   // LE_DET_LIVE flight detail LIVE + time remaining
    { 50, 72, 1, 1 },   // LE_DET_PROG flight detail progress bar
  };
};

extern Config cfg;

// effective weather-scope centre (custom location, or home when not enabled)
static inline float wxCtrLat() { return cfg.wxCustomLoc ? cfg.wxLat : cfg.lat; }
static inline float wxCtrLon() { return cfg.wxCustomLoc ? cfg.wxLon : cfg.lon; }

// persistence (LittleFS) — implemented in config.cpp
void loadConfig();
void saveConfig();
void sanitizeConfig();
