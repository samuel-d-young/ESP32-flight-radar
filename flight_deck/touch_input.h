// touch_input.h — unified gesture engine (ported from flight_radar_eosnow).
// Polls the CST816 raw and turns finger motion into deterministic gestures:
//   tap / double-tap / hold, fast flick (swipe L/R/U/D),
//   hold >260 ms then drag = TE_DRAG (pan, dx/dy per step),
//   double-tap then slide up/down = TE_ZOOM (single-finger pinch substitute).
// Call touchPollGesture() every loop; it returns true when an event is ready.
#pragma once
#include "canvas.h"

bool touchPollGesture(TouchEvent& ev);
