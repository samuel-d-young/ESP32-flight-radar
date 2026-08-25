// Arduino_GC9B72.h — sketch-local Arduino_GFX driver for the 2.1" 360x360
// round GC9B72 SPI panel (Arduino_GFX has no GC9B72 class of its own; the
// GC9A01 placeholder the sketch used before is 240x240 with the wrong init).
//
// Init sequence ported from Espressif's esp_lcd_gc9b71 component (GC9B71 is
// the same controller family; sequence from esp-iot-solution, Apache-2.0):
// https://github.com/espressif/esp-iot-solution/tree/master/components/display/lcd/esp_lcd_gc9b71
//
// If colours come out swapped (red shows as blue), change the MADCTL values in
// setRotation() from 0x08/0x68/0xC8/0xA8 to 0x00/0x60/0xC0/0xA0 (RGB vs BGR).
#pragma once
#include "build_config.h"
#if USE_ARDUINO_GFX
#include <Arduino_GFX_Library.h>

static const uint8_t gc9b72_init_operations[] = {
    BEGIN_WRITE,
    WRITE_COMMAND_8, 0xFE,               // inter-register enable
    WRITE_COMMAND_8, 0xEF,
    WRITE_C8_D8, 0x80, 0x11,
    WRITE_C8_D8, 0x81, 0x70,
    WRITE_C8_D8, 0x82, 0x09,
    WRITE_C8_D8, 0x83, 0x03,
    WRITE_C8_D8, 0x84, 0x62,
    WRITE_C8_D8, 0x89, 0x18,
    WRITE_C8_D8, 0x8A, 0x40,
    WRITE_C8_D8, 0x8B, 0x0A,
    WRITE_C8_D8, 0xEC, 0x07,
    WRITE_COMMAND_8, 0x74,
    WRITE_BYTES, 6, 0x01, 0x80, 0x00, 0x00, 0x00, 0x00,
    WRITE_C8_D8, 0x98, 0x3E,
    WRITE_C8_D8, 0x99, 0x3E,
    WRITE_C8_D16, 0xA1, 0x01, 0x04,
    WRITE_C8_D16, 0xA2, 0x01, 0x04,
    WRITE_C8_D8, 0xCB, 0x02,
    WRITE_C8_D16, 0x7C, 0xB6, 0x24,
    WRITE_C8_D8, 0xAC, 0x74,
    WRITE_C8_D8, 0xF6, 0x80,
    WRITE_C8_D16, 0xB5, 0x09, 0x09,
    WRITE_C8_D16, 0xEB, 0x01, 0x81,
    WRITE_COMMAND_8, 0x60,
    WRITE_BYTES, 4, 0x38, 0x06, 0x13, 0x56,
    WRITE_COMMAND_8, 0x63,
    WRITE_BYTES, 4, 0x38, 0x08, 0x13, 0x56,
    WRITE_COMMAND_8, 0x61,
    WRITE_BYTES, 4, 0x3B, 0x1B, 0x58, 0x38,
    WRITE_COMMAND_8, 0x62,
    WRITE_BYTES, 4, 0x3B, 0x1B, 0x58, 0x38,
    WRITE_COMMAND_8, 0x64,
    WRITE_BYTES, 6, 0x38, 0x0A, 0x73, 0x16, 0x13, 0x56,
    WRITE_COMMAND_8, 0x66,
    WRITE_BYTES, 6, 0x38, 0x0B, 0x73, 0x17, 0x13, 0x56,
    WRITE_COMMAND_8, 0x68,
    WRITE_BYTES, 7, 0x00, 0x0B, 0x22, 0x0B, 0x22, 0x1C, 0x1C,
    WRITE_COMMAND_8, 0x69,
    WRITE_BYTES, 7, 0x00, 0x0B, 0x26, 0x0B, 0x26, 0x1C, 0x1C,
    WRITE_C8_D16, 0x6A, 0x15, 0x00,
    WRITE_COMMAND_8, 0x6E,
    WRITE_BYTES, 32,
    0x08, 0x02, 0x1A, 0x00, 0x12, 0x12, 0x11, 0x11,
    0x14, 0x14, 0x13, 0x13, 0x04, 0x19, 0x1E, 0x1D,
    0x1D, 0x1E, 0x19, 0x04, 0x0B, 0x0B, 0x0C, 0x0C,
    0x09, 0x09, 0x0A, 0x0A, 0x00, 0x1A, 0x01, 0x07,
    WRITE_COMMAND_8, 0x6C,
    WRITE_BYTES, 7, 0xCC, 0x0C, 0xCC, 0x84, 0xCC, 0x04, 0x50,
    WRITE_C8_D8, 0x7D, 0x72,
    WRITE_COMMAND_8, 0x70,
    WRITE_BYTES, 10, 0x02, 0x03, 0x09, 0x07, 0x09, 0x03, 0x09, 0x07, 0x09, 0x03,
    WRITE_COMMAND_8, 0x90,
    WRITE_BYTES, 4, 0x06, 0x06, 0x05, 0x06,
    WRITE_COMMAND_8, 0x93,
    WRITE_BYTES, 3, 0x45, 0xFF, 0x00,
    WRITE_C8_D8, 0xC3, 0x15,
    WRITE_C8_D8, 0xC4, 0x36,
    WRITE_C8_D8, 0xC9, 0x3D,
    WRITE_COMMAND_8, 0xF0,
    WRITE_BYTES, 6, 0x47, 0x07, 0x0A, 0x0A, 0x00, 0x29,
    WRITE_COMMAND_8, 0xF2,
    WRITE_BYTES, 6, 0x47, 0x07, 0x0A, 0x0A, 0x00, 0x29,
    WRITE_COMMAND_8, 0xF1,
    WRITE_BYTES, 6, 0x42, 0x91, 0x10, 0x2D, 0x2F, 0x6F,
    WRITE_COMMAND_8, 0xF3,
    WRITE_BYTES, 6, 0x42, 0x91, 0x10, 0x2D, 0x2F, 0x6F,
    WRITE_C8_D8, 0xF9, 0x30,
    WRITE_C8_D8, 0xBE, 0x11,
    WRITE_C8_D16, 0xFB, 0x00, 0x00,
    WRITE_C8_D8, 0x3A, 0x55,             // COLMOD: 16-bit RGB565
    WRITE_COMMAND_8, 0x11,               // sleep out
    DELAY, 120,
    WRITE_COMMAND_8, 0x29,               // display on
    DELAY, 20,
    END_WRITE,
};

class Arduino_GC9B72 : public Arduino_TFT {
public:
  Arduino_GC9B72(Arduino_DataBus* bus, int8_t rst = GFX_NOT_DEFINED, uint8_t r = 0,
                 bool ips = true, int16_t w = 360, int16_t h = 360)
      : Arduino_TFT(bus, rst, r, ips, w, h, 0, 0, 0, 0) {}

  bool begin(int32_t speed = GFX_NOT_DEFINED) override {
    _override_datamode = SPI_MODE0;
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

  void invertDisplay(bool i) override {
    _bus->sendCommand(_ips ? (i ? 0x20 : 0x21) : (i ? 0x21 : 0x20)); // INVOFF/INVON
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
    invertDisplay(false);
  }
};

#endif // USE_ARDUINO_GFX
