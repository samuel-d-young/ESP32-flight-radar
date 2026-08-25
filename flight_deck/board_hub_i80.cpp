// board_hub_i80.cpp — native ESP32-S3 i80 (LCD_CAM) driver for the 3.5"
// ST7796 16-bit parallel hub panel. Arduino_GFX's hardware LCD bus class is
// compiled out on esp32 core 3.x, and its bit-banged fallback has ragged
// signal edges that glitch on jumper-wire builds. This drives the panel with
// Espressif's esp_lcd i80 API instead: hardware-timed WR strobe + DMA at a
// deliberately conservative clock. Init/rotation values ported from
// Arduino_GFX's Arduino_ST7796 driver.
#include "build_config.h"
#include <Arduino.h>
#include "board_profiles.h"

#if CONFIG_IDF_TARGET_ESP32S3

#include "esp_lcd_panel_io.h"
#if __has_include("esp_lcd_io_i80.h")
#include "esp_lcd_io_i80.h"
#endif
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define HUB_I80_PCLK_HZ    (8 * 1000 * 1000)  // raise toward 20 MHz once clean
#define HUB_I80_STRIP_ROWS 20                 // rows per DMA chunk

static esp_lcd_i80_bus_handle_t  s_bus   = nullptr;
static esp_lcd_panel_io_handle_t s_io    = nullptr;
static SemaphoreHandle_t         s_done  = nullptr;
static uint16_t*                 s_strip = nullptr;

static bool IRAM_ATTR onColorDone(esp_lcd_panel_io_handle_t,
                                  esp_lcd_panel_io_event_data_t*, void*) {
  BaseType_t hp = pdFALSE;
  xSemaphoreGiveFromISR(s_done, &hp);
  return hp == pdTRUE;
}

static void cmd(uint8_t c, const uint8_t* d = nullptr, size_t n = 0) {
  esp_lcd_panel_io_tx_param(s_io, c, d, n);
}
static void cmd1(uint8_t c, uint8_t v) { cmd(c, &v, 1); }

bool hubI80Init(const BoardProfile& p) {
  if (p.rst >= 0) {
    pinMode(p.rst, OUTPUT);
    digitalWrite(p.rst, HIGH); delay(100);
    digitalWrite(p.rst, LOW);  delay(120);
    digitalWrite(p.rst, HIGH); delay(120);
  }
  if (p.rd >= 0) { pinMode(p.rd, OUTPUT); digitalWrite(p.rd, HIGH); }  // RD idle high

  esp_lcd_i80_bus_config_t bus_cfg = {};
  bus_cfg.clk_src     = LCD_CLK_SRC_DEFAULT;
  bus_cfg.dc_gpio_num = p.dc;
  bus_cfg.wr_gpio_num = p.wr;
  for (int i = 0; i < 16; i++) bus_cfg.data_gpio_nums[i] = HUB_D16[i];
  bus_cfg.bus_width          = 16;
  bus_cfg.max_transfer_bytes = (size_t)p.w * HUB_I80_STRIP_ROWS * 2;
  if (esp_lcd_new_i80_bus(&bus_cfg, &s_bus) != ESP_OK) return false;

  esp_lcd_panel_io_i80_config_t io_cfg = {};
  io_cfg.cs_gpio_num             = p.cs;
  io_cfg.pclk_hz                 = HUB_I80_PCLK_HZ;
  io_cfg.trans_queue_depth       = 4;
  io_cfg.on_color_trans_done     = onColorDone;
  io_cfg.user_ctx                = nullptr;
  io_cfg.lcd_cmd_bits            = 8;
  io_cfg.lcd_param_bits          = 8;
  io_cfg.dc_levels.dc_idle_level  = 0;
  io_cfg.dc_levels.dc_cmd_level   = 0;
  io_cfg.dc_levels.dc_dummy_level = 0;
  io_cfg.dc_levels.dc_data_level  = 1;
  if (esp_lcd_new_panel_io_i80(s_bus, &io_cfg, &s_io) != ESP_OK) return false;

  s_done  = xSemaphoreCreateBinary();
  s_strip = (uint16_t*) heap_caps_malloc((size_t)p.w * HUB_I80_STRIP_ROWS * 2,
                                         MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!s_done || !s_strip) return false;

  // ---- ST7796 init (ported from Arduino_GFX) ----
  cmd1(0x3A, 0x55);            // COLMOD: RGB565
  cmd1(0xF0, 0xC3);            // command set: enable part 1
  cmd1(0xF0, 0x96);            // command set: enable part 2
  cmd1(0xB4, 0x01);            // display inversion control
  { uint8_t d[] = {0x80, 0x22, 0x3B}; cmd(0xB6, d, 3); }
  { uint8_t d[] = {0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33}; cmd(0xE8, d, 8); }
  cmd1(0xC1, 0x06);
  cmd1(0xC2, 0xA7);
  cmd1(0xC5, 0x18);
  { uint8_t d[] = {0xF0,0x09,0x0B,0x06,0x04,0x15,0x2F,0x54,0x42,0x3C,0x17,0x14,0x18,0x1B};
    cmd(0xE0, d, 14); }        // gamma +
  { uint8_t d[] = {0xE0,0x09,0x0B,0x06,0x04,0x03,0x2B,0x43,0x42,0x3B,0x16,0x14,0x17,0x1B};
    cmd(0xE1, d, 14); }        // gamma -
  cmd1(0xF0, 0x3C);            // command set: disable
  cmd1(0xF0, 0x69);
  cmd(0x11); delay(120);       // sleep out

  uint8_t mad;                 // MADCTL by profile rotation (Arduino_GFX values)
  switch (p.rot) {
    case 90:  mad = 0x40 | 0x20 | 0x08; break;  // MX|MV|BGR  landscape
    case 180: mad = 0x40 | 0x80 | 0x08; break;  // MX|MY|BGR
    case 270: mad = 0x80 | 0x20 | 0x08; break;  // MY|MV|BGR  landscape flipped
    default:  mad = 0x08;               break;  // BGR        portrait
  }
  cmd1(0x36, mad);
  cmd(0x20);                   // inversion off (non-IPS panel)
  cmd(0x29); delay(25);        // display on
  return true;
}

// push the framebuffer in DMA strips through an internal-RAM bounce buffer
void hubI80Push(uint16_t* fbuf, int w, int h) {
  if (!s_io || !s_strip) return;
  uint8_t ca[4] = { 0, 0, (uint8_t)((w - 1) >> 8), (uint8_t)((w - 1) & 0xFF) };
  uint8_t ra[4] = { 0, 0, (uint8_t)((h - 1) >> 8), (uint8_t)((h - 1) & 0xFF) };
  cmd(0x2A, ca, 4);            // CASET
  cmd(0x2B, ra, 4);            // RASET
  for (int y = 0; y < h; y += HUB_I80_STRIP_ROWS) {
    int rows = h - y; if (rows > HUB_I80_STRIP_ROWS) rows = HUB_I80_STRIP_ROWS;
    memcpy(s_strip, fbuf + (size_t)y * w, (size_t)w * rows * 2);
    esp_lcd_panel_io_tx_color(s_io, (y == 0) ? 0x2C : 0x3C,   // RAMWR / continue
                              s_strip, (size_t)w * rows * 2);
    xSemaphoreTake(s_done, portMAX_DELAY);   // wait before reusing the strip
  }
}

#else  // non-S3 targets never use this path
bool hubI80Init(const BoardProfile&) { return false; }
void hubI80Push(uint16_t*, int, int) {}
#endif
