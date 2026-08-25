// touch_input.cpp — unified gesture engine, ported from flight_radar_eosnow's
// pollTouch(). Reads raw CST816 coordinates over I2C (bypassing the chip's own
// gesture engine so drags are smooth) and emits TouchEvents with gesture types.
#include <Arduino.h>
#include "build_config.h"
#include "touch_input.h"
#include "config.h"
#if 1   // always compiled - only called when boardProfile == 1
#include <Wire.h>
#include "Touch_CST816.h"     // CST816_ADDR; the chip lives on Wire1 (pins 1/3)

// tuning (same values as eosnow)
#define TAP_MOVE    14
#define SWIPE_MIN   40
#define SWIPE_TIME  500
#define HOLD_MS     550
#define DTAP_MS     320
#define PAN_HOLD_MS 260

extern bool xpt2046Point(int& x, int& y);   // touch_xpt2046.cpp (3.5" panel)

// raw touch poll: XPT2046 (hub panel) or CST816 on Wire1 (1.85" unit)
static bool touchPoint(int& x, int& y) {
  if (cfg.boardProfile == 0) return xpt2046Point(x, y);
  Wire1.beginTransmission(CST816_ADDR); Wire1.write(0x02);
  if (Wire1.endTransmission(true)) return false;
  Wire1.requestFrom((uint8_t)CST816_ADDR, (uint8_t)5);
  if (Wire1.available() < 5) return false;
  uint8_t n = Wire1.read(), xh = Wire1.read(), xl = Wire1.read(), yh = Wire1.read(), yl = Wire1.read();
  if (!n) return false;
  x = ((xh & 0x0F) << 8) | xl;
  y = ((yh & 0x0F) << 8) | yl;
  return true;
}

// small event queue (a release can mature a pending tap AND emit a swipe)
static TouchEvent q[4]; static int qn = 0;
static void push(uint8_t type, int x, int y, int dx = 0, int dy = 0) {
  if (qn < 4) { q[qn].type = type; q[qn].x = x; q[qn].y = y; q[qn].dx = dx; q[qn].dy = dy; qn++; }
}

bool touchPollGesture(TouchEvent& ev) {
  if (qn) { ev = q[0]; for (int i = 1; i < qn; i++) q[i-1] = q[i]; qn--; return true; }

  unsigned long now = millis();
  static unsigned long lastPoll = 0;
  if (now - lastPoll < 15) return false;
  lastPoll = now;

  static bool down = false, panning = false, held = false, zoomDrag = false;
  static int sx = 0, sy = 0, lx = 0, ly = 0, moveTot = 0;
  static unsigned long t0 = 0;
  static unsigned long tapT = 0; static int tapX = 0, tapY = 0;   // pending tap

  // pending single tap matured (no second tap arrived)
  if (tapT && !down && now - tapT > DTAP_MS) { push(TE_TAP, tapX, tapY); tapT = 0; }

  int px, py;
  bool isDown = touchPoint(px, py);

  if (isDown && !down) {                                   // ---- press ----
    down = true; panning = held = false;
    sx = lx = px; sy = ly = py; t0 = now; moveTot = 0;
    // second touch right after a tap -> zoom-drag mode
    zoomDrag = (tapT && now - tapT <= DTAP_MS && abs(px - tapX) + abs(py - tapY) < 70);
    if (zoomDrag) tapT = 0;
  } else if (isDown && down) {                             // ---- move ----
    int ddx = px - lx, ddy = py - ly;
    moveTot += abs(ddx) + abs(ddy);
    if (zoomDrag) {
      if (ddy) push(TE_ZOOM, px, py, 0, ddy);              // slide down = zoom out
    } else {
      if (!panning && now - t0 > PAN_HOLD_MS && moveTot > TAP_MOVE) {
        panning = true; push(TE_DRAG, px, py, px - sx, py - sy);
      } else if (panning && (ddx || ddy)) {
        push(TE_DRAG, px, py, ddx, ddy);
      }
    }
    if (!panning && !zoomDrag && !held && moveTot <= TAP_MOVE && now - t0 > HOLD_MS) {
      held = true; push(TE_HOLD, sx, sy);
    }
    lx = px; ly = py;
  } else if (!isDown && down) {                            // ---- release ----
    down = false;
    unsigned long dur = now - t0;
    int dx = lx - sx, dy = ly - sy;
    if (zoomDrag) {
      if (moveTot <= TAP_MOVE && dur < 300) push(TE_DTAP, sx, sy);   // clean double-tap
      zoomDrag = false;
    } else if (!panning && !held) {
      if (dur < SWIPE_TIME && abs(dx) >= SWIPE_MIN && abs(dx) > abs(dy)) {
        push(dx < 0 ? TE_SWIPE_L : TE_SWIPE_R, sx, sy, dx, dy);
      } else if (dur < SWIPE_TIME && abs(dy) >= SWIPE_MIN && abs(dy) > abs(dx)) {
        push(dy < 0 ? TE_SWIPE_U : TE_SWIPE_D, sx, sy, dx, dy);
      } else if (moveTot <= TAP_MOVE && dur < 500) {
        tapT = now; tapX = sx; tapY = sy;                  // wait for possible 2nd tap
      }
    }
    panning = held = false;
  }

  if (qn) { ev = q[0]; for (int i = 1; i < qn; i++) q[i-1] = q[i]; qn--; return true; }
  return false;
}

#else
bool touchPollGesture(TouchEvent&) { return false; }
#endif
