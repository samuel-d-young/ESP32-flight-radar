// board_profiles.h — one profile per panel (Module 7 §1). Adding a board = add a
// row here; no mode changes. Profile 0 is the default (the hub).
//
// HUB is now the 3.5" 480x320 ST7796U/ILI9486 "34P WithTouch" board — a 16-bit
// PARALLEL (8080) panel with XPT2046 touch. SPI panels (GC9B72/ST7789/ST77916)
// keep their SPI pins.
#pragma once
#include <Arduino.h>

enum Shape       { SHAPE_RECT = 0, SHAPE_ROUND = 1 };
enum BusType     { BUS_SPI = 0, BUS_PAR16 = 1 };
enum PanelDriver { DRV_ST77916, DRV_GC9B72, DRV_ST7789, DRV_ST7796, DRV_ILI9486 };

// 16-bit parallel data pins for the 3.5" hub board (D0..D15).
// EXAMPLE ESP32-S3 mapping — SET THESE TO YOUR ACTUAL WIRING. Avoids strapping
// (0/3/45/46), USB (19/20) and octal-PSRAM (26-37) pins.
static const int8_t HUB_D16[16] = { 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17 };

struct BoardProfile {
  const char* name;
  int16_t  w, h;        // logical pixels at the chosen rotation
  uint8_t  shape;       // SHAPE_RECT / SHAPE_ROUND
  uint16_t rot;         // 0/90/180/270
  uint8_t  driver;
  uint8_t  bus;         // BUS_SPI / BUS_PAR16
  bool     psram;       // true => full framebuffer (buffered Canvas)
  // SPI pins (-1 = n/a). ST77916 uses QSPI natively — see canvas.cpp.
  int8_t   sck, mosi, cs, dc, rst, bl;
  // parallel-16 control pins (used when bus == BUS_PAR16); data = HUB_D16[]
  int8_t   wr, rd;
  int8_t   touchCs;     // XPT2046 CS, -1 if none
};

// index 0 = default (hub).
static const BoardProfile BOARD_PROFILES[] = {
  // name                      w    h  shape       rot driver       bus        psram sck mosi cs dc rst bl  wr rd  tCS
  { "3.5in ST7796 par16 touch",480,320, SHAPE_RECT, 90, DRV_ST7796,  BUS_PAR16, true,  -1, -1, 39, 38,40, 41, 18,21,  42 },
  { "1.85in ST77916",          360,360, SHAPE_ROUND, 0, DRV_ST77916, BUS_SPI,   true,  12, 11, 10, 9, 8, -1, -1,-1,  -1 },
  { "2.1in GC9B72",            360,360, SHAPE_ROUND, 0, DRV_GC9B72,  BUS_SPI,   true,  12, 11, 10, 9, 8, -1, -1,-1,  -1 },
  { "1.9in ST7789 bar",        320,170, SHAPE_RECT, 90, DRV_ST7789,  BUS_SPI,   true,  12, 11, 10, 9, 8, -1, -1,-1,  -1 },
};
static const int N_BOARD_PROFILES = sizeof(BOARD_PROFILES)/sizeof(BOARD_PROFILES[0]);
