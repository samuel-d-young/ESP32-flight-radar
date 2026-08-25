# Flight Deck — Firmware (modular sketch) — WORKING build

One Arduino sketch, one image for every module. What a module *is* = `cfg.modeId`
+ its board profile. Built from the `plans/` docs, milestone order.

**This is the live-data build**: the hub fetches real ADS-B traffic
(adsb.lol / adsb.fi / airplanes.live / OpenSky, ported from the original sketch)
in a background task and multicasts it to the mesh. No demo generator.

## Before flashing (required)
1. **Create `build_config.h` first — it is not in the repo.** It holds WiFi and API
   secrets, so it is gitignored; the build will fail with *"build_config.h: No such
   file or directory"* until you make it:
   ```bash
   cp build_config.h.example build_config.h
   ```
   Then open it and set **`WIFI_SSID` / `WIFI_PASS`** (and optional `OPENSKY_ID/SECRET`).
2. Check `ACTIVE_BOARD` (1 = the 1.85″ ST77916 board you have now; 0 = 3.5″ parallel when it arrives).
3. Data source: default is keyless **adsb.lol** (`cfg.source=0`) so it shows traffic with no account. Optional: switch to adsb.fi (1), airplanes.live (2), or OpenSky (3, add `OPENSKY_ID/SECRET` for a usable quota) via the portal `POST /api/config?source=N`.

## Build
- **Board:** ESP32-S3 (N16R8). Match the radar build: PSRAM **OPI**, Flash **16 MB QIO**, **USB-CDC On Boot: Enabled**.
- **Libraries:** **ArduinoJson** (same as the original sketch). *GFX Library for Arduino* (Arduino_GFX) only when `ACTIVE_BOARD != 1`.
- Open `flight_deck.ino` in Arduino IDE (all files in this folder compile together). The ST77916/CST816/TCA9554 native drivers are bundled.

## Hub board — 3.5" ST7796/ILI9486, 16-bit parallel + touch
Board **profile 0** (the default) is the 3.5" 480×320 "34P WithTouch" panel: a
16-bit **parallel** (8080) bus, not SPI. Set the 16 data pins + WR/RD/DC/CS/RST in
`board_profiles.h` (`HUB_D16[]` and the profile row) to **your actual wiring** —
the committed pins are an example that avoids S3 strapping/USB/PSRAM pins. XPT2046
touch is on its own SPI + CS. If your unit is the ILI9486 controller, set the
profile `driver` to `DRV_ILI9486`. Other panels (ST77916 / GC9B72 / ST7789) stay
on SPI as before.

## File map
| File | Role |
|---|---|
| `flight_deck.ino` | setup/loop: wifi, NTP, registry, mesh, portal, per-frame render |
| `config.h/.cpp` | global + per-module `Config` (spec §4.2) + LittleFS persistence |
| `aircraft.h` | shared `Aircraft` + `Fleet` (spec §4.3) |
| `common.h` | RGB565 + colours + geo math |
| `board_profiles.h` | one row per panel (Module 7 §1) — add a board here |
| `canvas.h/.cpp` | **Canvas HAL** — framebuffer + primitives; modes draw only through this |
| `mode.h` / `mode_registry.cpp` | `Mode` interface + registry + active-mode switching (§2) |
| `mode_radar.cpp` | **Module 1** PPI radar (implemented over Canvas) |
| `mode_closest.cpp` | Module 4 nearest-aircraft card |
| `mode_weather.cpp` | Module 2 weather PPI (scope + slots; RainViewer TODO) |
| `mode_map3d.cpp` | Module 3 isometric stalks (coastline TODO) |
| `mode_zulu.cpp` | Module 5 Zulu clock (+ METAR strip TODO) |
| `mode_departures.cpp` | Module 6 traffic strip (+ touch control UI TODO) |
| `net_wire.h/.cpp` | multicast packet encode/decode (spec §5.1) |
| `net_mesh.h/.cpp` | mDNS + lowest-MAC election + heartbeat + data path (§3.2/3.3/3.4) |
| `portal.h/.cpp` | REST API served by every module (spec §5.2) |
| `data_adsb.h/.cpp` | hub data source — **real ADS-B fetch** (adsb.lol / adsb.fi / airplanes.live / OpenSky) |

## What works vs what's stubbed
**Implemented (working):** real ADS-B fetch — `fetchReadsb` (adsb.lol / adsb.fi /
airplanes.live) + `fetchOpenSky` with token auth, ported from the original sketch,
running in a background FreeRTOS task with a mutex-guarded fleet handoff; Canvas
HAL + primitives; ST77916 native-driver bridge (board you have now) incl. CST816
touch dispatch; mode registry + switching; `Config` + LittleFS with first-boot
credential injection; multicast wire format; hub election + heartbeat + multicast
send/receive; REST API (`/api/modules|modes|mode|config|identify|status`);
`mode_radar` full PPI with live traffic; functional starters for closest / zulu /
departures / weather / map3d. An offline banner shows if WiFi isn't configured.

**Still TODO (mapped to plans):**
- 3.5″ parallel board: set `HUB_D16[]` + WR/RD/DC/CS/RST to your wiring, confirm ST7796U vs ILI9486, and add XPT2046 touch read. Verify **GC9B72** init for the round satellites.
- Improv + captive WiFi setup portal (credentials currently come from `build_config.h`).
- Per-mode depth: radar pan/zoom/trails/themes/detail pages; weather RainViewer; map3d coastline + remote view; zulu METAR fetch; departures touch UI + real schedule.
- Portal `/api/modules` should enumerate mesh peers (mDNS/hello table), not just self.
- Route lookup (`orig→dest`) and the OpenSky /tracks flight path (present in the original sketch, not yet ported).

## Add a mode
1. New `mode_x.cpp`: define `render(Canvas&, const Fleet&)`, a `const Mode MODE_X{...}`, and `void register_mode_x(){ registerMode(&MODE_X); }`.
2. Declare + call `register_mode_x()` in `mode_registry.cpp :: registerAllModes()`.

## Add a board
Add a row to `BOARD_PROFILES[]` (name, w, h, shape, rotation, driver, psram, pins).
Set `cfg.boardProfile` (or pick at first boot). No mode changes needed.

## Flash to different roles
All six modules run this same build. Set `cfg.modeId` (via the portal
`/api/mode?id=…` or serial) to pick radar / closest / weather / map3d / zulu /
departures. Hub is auto-elected (lowest MAC with internet); set `cfg.role` to
force hub/satellite.
