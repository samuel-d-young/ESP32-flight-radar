// maptiles.h — on-device raster map background (Module 1 terrain). Fetches
// CARTO/OSM map tiles over WiFi and decodes them (PNGdec) into an RGB565 image
// reprojected to the radar's projection. Refreshes when home/range/style change.
//
// Requires the "PNGdec" library (bitbank2) via the Arduino Library Manager.
// Without it the module compiles to no-ops and mapBgLive() returns nullptr, so
// the radar just falls back to the vector coastline / baked mapbg.h.
#pragma once
#include <Arduino.h>

// Radar/map projection geometry for a canvas of W x H. mode_radar.cpp and
// maptiles.cpp MUST agree on this: the baked map is blitted straight into the
// framebuffer, so a disagreement lands it at the wrong stride and offset.
// maptiles.cpp used to hardcode the 360x360 answer, which corrupted every
// panel that was not 360x360. At 360x360 this returns the old 180/168/160.
static inline void radarViewGeom(int W, int H, int& cx, int& cy, int& maxr) {
  cx   = W / 2;
  cy   = (int)(H * 168.0f / 360.0f);          // slight upward bias leaves banner room
  maxr = (W < H ? W : H) / 2 - 20;
}

void            mapBegin(int cw, int ch);  // allocate buffers at the canvas size + start the fetch task
int             mapW();           // map/weather buffer width  (= canvas w)
int             mapH();           // map/weather buffer height (= canvas h)
const uint16_t* mapBgLive();      // ready RGB565 base-map background (mapW x mapH) or nullptr
const uint16_t* wxBgLive();       // latest RGB565 RainViewer precip frame (mapW x mapH) or nullptr
int             wxFrameCount();   // baked animation frames (0 = none ready)
const uint16_t* wxFrame(int i);   // frame i (0 = oldest .. count-1 = latest) or nullptr
const char*     wxStatus();       // human-readable fetch state (shown while no frames)
const uint16_t* wxMapLive();      // ground map baked at the weather scope, or nullptr
