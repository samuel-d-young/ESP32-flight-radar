// Arduino_GC9B72.h — sketch-local Arduino_GFX driver for the 2.1" 360x360
// round GC9B72 SPI panel (Arduino_GFX has no GC9B72 class of its own).
//
// Init sequence transcribed from xboot/xstar `fb-gc9b72.c` by Jianjun Jiang
// (MIT) — the only known-good public GC9B72 table — via the verified ESPHome
// config at github.com/samuel-d-young/esphome-gc9b72-360x360, which
// cross-checked it byte-for-byte against MaliosDark/Arduino_GC9B72 and ran it
// on this exact panel on 2026-08-24.
//
// This REPLACES an earlier table taken from Espressif's esp_lcd_gc9b71
// component. GC9B71 is a close relative, not this controller, and its table
// does not drive this panel correctly: the display lights and accepts data, so
// it looks like a wiring problem, but a uniform fill comes out banded.
//
// Colour notes, all from the verified config:
//   * COLMOD is 0x3A 0x05 (16 bit/px). It must agree with the two-bytes-per-
//     pixel the bus actually sends, or the panel renders stripes.
//   * MADCTL carries BGR (bit 3) — setRotation() writes 0x08/0x68/0xC8/0xA8.
//     If red and blue swap, use 0x00/0x60/0xC0/0xA0. Colour ORDER cannot make
//     a black background white, so do not chase it for that symptom.
//   * Inversion stays OFF. The verified table never sends 0x20/0x21 and the
//     working config is invert_colors:false; tftInit() sends an explicit INVOFF
//     so the panel starts in a known state.
#pragma once
#include "build_config.h"
#if USE_ARDUINO_GFX
#include <Arduino_GFX_Library.h>

static const uint8_t gc9b72_init_operations[] = {
    BEGIN_WRITE,
    // ---- unlock the inner (vendor) register page ----
    WRITE_COMMAND_8, 0xFE,
    WRITE_COMMAND_8, 0xEF,

    // ---- power / regulator / gate timing ----
    WRITE_C8_D8, 0x80, 0x19,
    WRITE_C8_D8, 0x82, 0x09,
    WRITE_C8_D8, 0x83, 0x03,
    WRITE_C8_D8, 0x88, 0x00,
    WRITE_C8_D8, 0x89, 0x38,
    WRITE_C8_D8, 0x8A, 0x40,
    WRITE_C8_D8, 0x8B, 0x0A,
    WRITE_C8_D8, 0x8C, 0x00,
    WRITE_C8_D8, 0x81, 0xFF,
    WRITE_C8_D8, 0x84, 0xFF,
    WRITE_C8_D8, 0x85, 0xFF,
    WRITE_C8_D8, 0x86, 0xFF,
    WRITE_C8_D8, 0x87, 0xFF,
    WRITE_C8_D8, 0x8E, 0xFF,
    WRITE_C8_D8, 0x8F, 0xFF,
    WRITE_C8_D8, 0x98, 0x3E,
    WRITE_C8_D8, 0x99, 0x3E,
    WRITE_C8_D8, 0x7D, 0x72,
    WRITE_COMMAND_8, 0x70,
    WRITE_BYTES, 10, 0x02, 0x03, 0x03, 0x06, 0x03, 0x03, 0x09, 0x07, 0x09, 0x03,
    WRITE_COMMAND_8, 0x90,
    WRITE_BYTES, 4, 0x06, 0x06, 0x01, 0x01,
    WRITE_COMMAND_8, 0x93,
    WRITE_BYTES, 3, 0x02, 0xFF, 0x00,
    WRITE_C8_D8, 0xCB, 0x02,
    WRITE_COMMAND_8, 0xFB,
    WRITE_BYTES, 2, 0x00, 0x00,
    WRITE_C8_D8, 0xF6, 0xC0,
    WRITE_COMMAND_8, 0x6C,
    WRITE_BYTES, 7, 0x00, 0x00, 0x22, 0x00, 0xCC, 0x04, 0x58,
    WRITE_COMMAND_8, 0xAA,
    WRITE_BYTES, 2, 0x0B, 0x00,
    WRITE_C8_D8, 0xEC, 0x07,
    WRITE_C8_D8, 0xF9, 0x40,
    WRITE_COMMAND_8, 0xEB,
    WRITE_BYTES, 2, 0x01, 0x67,
    WRITE_COMMAND_8, 0x74,
    WRITE_BYTES, 6, 0x01, 0x60, 0x00, 0x00, 0x00, 0x00,
    WRITE_COMMAND_8, 0xB5,
    WRITE_BYTES, 3, 0x14, 0x14, 0x14,

    // ---- gate driver / source mux mapping (32 bytes) ----
    WRITE_COMMAND_8, 0x6E,
    WRITE_BYTES, 32,
    0x0B, 0x0B, 0x09, 0x09, 0x13, 0x13, 0x11, 0x11,
    0x16, 0x15, 0x01, 0x04, 0x00, 0x0D, 0x1D, 0x00,
    0x00, 0x1D, 0x0D, 0x00, 0x04, 0x08, 0x15, 0x16,
    0x12, 0x12, 0x14, 0x14, 0x0A, 0x0A, 0x0C, 0x0C,

    // ---- panel drive waveforms ----
    WRITE_COMMAND_8, 0x60,
    WRITE_BYTES, 4, 0x38, 0x1C, 0x13, 0x56,
    WRITE_COMMAND_8, 0x61,
    WRITE_BYTES, 4, 0xF8, 0x0A, 0x13, 0x56,
    WRITE_COMMAND_8, 0x62,
    WRITE_BYTES, 4, 0xF8, 0x0B, 0x13, 0x56,
    WRITE_COMMAND_8, 0x63,
    WRITE_BYTES, 4, 0x38, 0x1C, 0x13, 0x56,
    WRITE_COMMAND_8, 0x64,
    WRITE_BYTES, 6, 0x38, 0x20, 0x72, 0xF8, 0x13, 0x56,
    WRITE_COMMAND_8, 0x65,
    WRITE_BYTES, 6, 0x78, 0x1A, 0x70, 0x0B, 0x56, 0x13,
    WRITE_COMMAND_8, 0x66,
    WRITE_BYTES, 6, 0x38, 0x24, 0x72, 0xFC, 0x13, 0x56,
    WRITE_COMMAND_8, 0x68,
    WRITE_BYTES, 7, 0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A,
    WRITE_COMMAND_8, 0x69,
    WRITE_BYTES, 7, 0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A,
    WRITE_COMMAND_8, 0x6A,
    WRITE_BYTES, 2, 0x00, 0x00,

    // ---- pixel format + memory access ----
    WRITE_C8_D8, 0x3A, 0x05,             // COLMOD: 16 bit/px, RGB565
    WRITE_C8_D8, 0x36, 0x00,             // MADCTL; setRotation() rewrites this

    // ---- VCOM / power levels ----
    WRITE_COMMAND_8, 0x7C,
    WRITE_BYTES, 2, 0xB6, 0x29,
    WRITE_C8_D8, 0xAC, 0x40,
    WRITE_C8_D8, 0xC3, 0x1A,
    WRITE_C8_D8, 0xC4, 0x24,
    WRITE_C8_D8, 0xC9, 0x2F,

    // ---- gamma (positive/negative, both banks) ----
    WRITE_COMMAND_8, 0xF0,
    WRITE_BYTES, 6, 0x11, 0x17, 0x08, 0x06, 0x05, 0x38,
    WRITE_COMMAND_8, 0xF1,
    WRITE_BYTES, 6, 0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F,
    WRITE_COMMAND_8, 0xF2,
    WRITE_BYTES, 6, 0x11, 0x17, 0x08, 0x06, 0x05, 0x38,
    WRITE_COMMAND_8, 0xF3,
    WRITE_BYTES, 6, 0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F,

    WRITE_C8_D8, 0xB4, 0x0A,
    WRITE_C8_D8, 0x35, 0x00,             // TE line on, mode 0

    // ---- lock the inner register page ----
    WRITE_COMMAND_8, 0xFE,
    WRITE_COMMAND_8, 0xEE,

    // xboot issues these back-to-back; the DCS-conformant delays are safer.
    WRITE_COMMAND_8, 0x11,               // SLPOUT
    DELAY, 120,
    WRITE_COMMAND_8, 0x29,               // DISPON
    DELAY, 20,
    END_WRITE,
};

class Arduino_GC9B72 : public Arduino_TFT {
public:
  Arduino_GC9B72(Arduino_DataBus* bus, int8_t rst = GFX_NOT_DEFINED, uint8_t r = 0,
                 bool ips = true, int16_t w = 360, int16_t h = 360)
      : Arduino_TFT(bus, rst, r, ips, w, h, 0, 0, 0, 0) {}

  bool begin(int32_t speed = GFX_NOT_DEFINED) override {
    _override_datamode = SPI_MODE0;      // matches xboot's reference driver
    return Arduino_TFT::begin(speed);
  }

  void writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t h) override {
    if ((x != _currentX) || (w != _currentW) || (y != _currentY) || (h != _currentH)) {
      _bus->writeC8D16D16(0x2A, x + _xStart, x + w - 1 + _xStart);   // CASET
      _bus->writeC8D16D16(0x2B, y + _yStart, y + h - 1 + _yStart);   // RASET
      _currentX = x; _currentY = y; _currentW = w; _currentH = h;
    }
    _bus->writeCommand(0x2C);                                        // RAMWR
  }

  void setRotation(uint8_t r) override {
    Arduino_TFT::setRotation(r);
    switch (_rotation) {
      case 3:  r = 0xA8; break;
      case 2:  r = 0xC8; break;
      case 1:  r = 0x68; break;
      default: r = 0x08; break;    // BGR order; see header note if R/B swapped
    }
    _bus->beginWrite();
    _bus->writeC8D8(0x36, r);      // MADCTL
    _bus->endWrite();
  }

  // Literal INVON/INVOFF. The _ips twist that Arduino_GFX's GC9A01-family
  // drivers use inverts this panel: it made invertDisplay(false) send INVON,
  // which renders black as white -- a light background on every screen.
  void invertDisplay(bool i) override {
    _bus->sendCommand(i ? 0x21 : 0x20);        // INVON : INVOFF
  }

  void displayOn() override  { _bus->sendCommand(0x11); delay(120); }
  void displayOff() override { _bus->sendCommand(0x10); delay(120); }

protected:
  void tftInit() override {
    if (_rst != GFX_NOT_DEFINED) {
      pinMode(_rst, OUTPUT);
      digitalWrite(_rst, HIGH); delay(120);
      digitalWrite(_rst, LOW);  delay(120);
      digitalWrite(_rst, HIGH); delay(120);
    }
    _bus->batchOperation(gc9b72_init_operations, sizeof(gc9b72_init_operations));
    invertDisplay(false);        // explicit INVOFF: verified config is not inverted
  }
};

#endif // USE_ARDUINO_GFX
