// Arduino_GC9B72.h - 2.1" 360x360 round SPI TFT (Galaxycore GC9B72), for Arduino_GFX.
//
// PROVENANCE
//   Init table generated mechanically from
//   samuel-d-young/esphome-gc9b72-360x360 : gc9b72-init-sequence.yaml,
//   which is transcribed from xboot/xstar  driver/framebuffer/fb-gc9b72.c
//   (MIT, Jianjun Jiang) and cross-checked byte-for-byte against
//   MaliosDark/Arduino_GC9B72. That YAML is verified on real hardware
//   (2026-08-24, ESP32-S3-N16R8, ESPHome 2026.8.0).
//
//   Do NOT hand-tune the gamma or gate-timing registers. If this table does not
//   work, the module is a different panel behind the same controller.
//
// DIFFERENCES FROM THE ESPHOME VERSION (both deliberate)
//   * SLPOUT (0x11) and DISPON (0x29) are appended here with their delays.
//     ESPHome adds them itself, so they are absent from the YAML. Arduino_GFX
//     does not, so they must be here or the panel stays asleep and blank.
//   * COLMOD (0x3A 0x05, RGB565) is left in the table. ESPHome overrides 0x3A
//     from `pixel_mode`; Arduino_GFX does not touch it, so the table's value is
//     what reaches the panel. It must stay 0x05 - 16 bit/px.
//
// MADCTL / COLOUR ORDER
//   setRotation() writes MADCTL and is what actually decides orientation and
//   colour order - not the 0x36 in the table above, which it overwrites.
//   The values below have bit 3 (0x08) set = BGR, which is what the verified
//   ESPHome config resolves to (`color_order: BGR`).
//   >> If red and blue appear swapped, clear the 0x08 bit in all four cases
//      in Arduino_GC9B72.cpp setRotation() (0x08->0x00, 0x68->0x60,
//      0xC8->0xC0, 0xA8->0xA0).
//   >> If the image is mirrored or rotated, change the rotation index, not this.

#ifndef _ARDUINO_GC9B72_H_
#define _ARDUINO_GC9B72_H_

#include "build_config.h"
#if USE_ARDUINO_GFX

#include <Arduino_GFX_Library.h>

#define GC9B72_TFTWIDTH 360
#define GC9B72_TFTHEIGHT 360

#define GC9B72_SPI_HZ 20000000 // 20 MHz = the conservative, known-good rate from the
                               // verified ESPHome config. xboot's reference driver runs
                               // this panel at 50 MHz; raise only once it is rendering.

#define GC9B72_RST_DELAY 120
#define GC9B72_SLPIN_DELAY 120
#define GC9B72_SLPOUT_DELAY 120

#define GC9B72_SWRESET 0x01
#define GC9B72_SLPIN 0x10
#define GC9B72_SLPOUT 0x11
#define GC9B72_INVOFF 0x20
#define GC9B72_INVON 0x21
#define GC9B72_DISPOFF 0x28
#define GC9B72_DISPON 0x29
#define GC9B72_CASET 0x2A
#define GC9B72_RASET 0x2B
#define GC9B72_RAMWR 0x2C
#define GC9B72_MADCTL 0x36
#define GC9B72_COLMOD 0x3A

static const uint8_t gc9b72_init_operations[] = {
    BEGIN_WRITE,

    WRITE_COMMAND_8, 0xFE,
    WRITE_COMMAND_8, 0xEF,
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
    WRITE_C8_BYTES, 0x70, 10, 0x02, 0x03, 0x03, 0x06, 0x03, 0x03, 0x09, 0x07, 0x09, 0x03,
    WRITE_C8_BYTES, 0x90, 4, 0x06, 0x06, 0x01, 0x01,
    WRITE_C8_BYTES, 0x93, 3, 0x02, 0xFF, 0x00,
    WRITE_C8_D8, 0xCB, 0x02,
    WRITE_C8_D16, 0xFB, 0x00, 0x00,
    WRITE_C8_D8, 0xF6, 0xC0,
    WRITE_C8_BYTES, 0x6C, 7, 0x00, 0x00, 0x22, 0x00, 0xCC, 0x04, 0x58,
    WRITE_C8_D16, 0xAA, 0x0B, 0x00,
    WRITE_C8_D8, 0xEC, 0x07,
    WRITE_C8_D8, 0xF9, 0x40,
    WRITE_C8_D16, 0xEB, 0x01, 0x67,
    WRITE_C8_BYTES, 0x74, 6, 0x01, 0x60, 0x00, 0x00, 0x00, 0x00,
    WRITE_C8_BYTES, 0xB5, 3, 0x14, 0x14, 0x14,
    WRITE_C8_BYTES, 0x6E, 32, 0x0B, 0x0B, 0x09, 0x09, 0x13, 0x13, 0x11, 0x11, 0x16, 0x15, 0x01, 0x04, 0x00, 0x0D, 0x1D, 0x00, 0x00, 0x1D, 0x0D, 0x00, 0x04, 0x08, 0x15, 0x16, 0x12, 0x12, 0x14, 0x14, 0x0A, 0x0A, 0x0C, 0x0C,
    WRITE_C8_BYTES, 0x60, 4, 0x38, 0x1C, 0x13, 0x56,
    WRITE_C8_BYTES, 0x61, 4, 0xF8, 0x0A, 0x13, 0x56,
    WRITE_C8_BYTES, 0x62, 4, 0xF8, 0x0B, 0x13, 0x56,
    WRITE_C8_BYTES, 0x63, 4, 0x38, 0x1C, 0x13, 0x56,
    WRITE_C8_BYTES, 0x64, 6, 0x38, 0x20, 0x72, 0xF8, 0x13, 0x56,
    WRITE_C8_BYTES, 0x65, 6, 0x78, 0x1A, 0x70, 0x0B, 0x56, 0x13,
    WRITE_C8_BYTES, 0x66, 6, 0x38, 0x24, 0x72, 0xFC, 0x13, 0x56,
    WRITE_C8_BYTES, 0x68, 7, 0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A,
    WRITE_C8_BYTES, 0x69, 7, 0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A,
    WRITE_C8_D16, 0x6A, 0x00, 0x00,
    WRITE_C8_D8, 0x3A, 0x05,  // COLMOD: 16 bit/px, RGB565
    WRITE_C8_D8, 0x36, 0x00,  // MADCTL: no mirror, no swap, RGB order
    WRITE_C8_D16, 0x7C, 0xB6, 0x29,
    WRITE_C8_D8, 0xAC, 0x40,
    WRITE_C8_D8, 0xC3, 0x1A,
    WRITE_C8_D8, 0xC4, 0x24,
    WRITE_C8_D8, 0xC9, 0x2F,
    WRITE_C8_BYTES, 0xF0, 6, 0x11, 0x17, 0x08, 0x06, 0x05, 0x38,
    WRITE_C8_BYTES, 0xF1, 6, 0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F,
    WRITE_C8_BYTES, 0xF2, 6, 0x11, 0x17, 0x08, 0x06, 0x05, 0x38,
    WRITE_C8_BYTES, 0xF3, 6, 0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F,
    WRITE_C8_D8, 0xB4, 0x0A,
    WRITE_C8_D8, 0x35, 0x00,  // TE line on, mode 0
    WRITE_COMMAND_8, 0xFE,
    WRITE_COMMAND_8, 0xEE,

    // Arduino_GFX does not append these - see note at top of file.
    WRITE_COMMAND_8, GC9B72_SLPOUT,
    END_WRITE,

    DELAY, GC9B72_SLPOUT_DELAY,

    BEGIN_WRITE,
    WRITE_COMMAND_8, GC9B72_DISPON,
    END_WRITE,

    DELAY, 20};

class Arduino_GC9B72 : public Arduino_TFT
{
public:
  Arduino_GC9B72(
      Arduino_DataBus *bus, int8_t rst = GFX_NOT_DEFINED, uint8_t r = 0,
      bool ips = false, int16_t w = GC9B72_TFTWIDTH, int16_t h = GC9B72_TFTHEIGHT,
      uint8_t col_offset1 = 0, uint8_t row_offset1 = 0, uint8_t col_offset2 = 0, uint8_t row_offset2 = 0);

  bool begin(int32_t speed = GFX_NOT_DEFINED) override;
  void writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t h) override;
  void setRotation(uint8_t r) override;
  void invertDisplay(bool) override;
  void displayOn() override;
  void displayOff() override;

protected:
  void tftInit() override;
};

#endif // USE_ARDUINO_GFX
#endif // _ARDUINO_GC9B72_H_
