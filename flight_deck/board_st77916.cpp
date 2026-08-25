// board_st77916.cpp — bridge the existing 1.85" ST77916 QSPI board (the board you
// already own) to the Canvas HAL. Overrides the weak panelInitNative() /
// panelPushNative() hooks in canvas.cpp so DRV_ST77916 uses the native driver
// (esp_lcd_st77916 + TCA9554 + CST816) instead of Arduino_GFX.
//
// This file is only needed when a module actually uses profile DRV_ST77916.
#include "build_config.h"
#if 1   // always compiled - the board is auto-detected at runtime (setup())
#include <Arduino.h>
#include "config.h"
#include "canvas.h"
#include "Display_ST77916.h"     // LCD_Init, LCD_addWindow, Set_Backlight
#include "I2C_Driver.h"          // I2C_Init
#include "TCA9554PWR.h"          // TCA9554PWR_Init
#include "Touch_CST816.h"        // Touch_Init, Touch_Loop, touch_data

// panel bring-up: same sequence as the original sketch's setup()
extern "C" void panelInitNative() {
  I2C_Init();
  TCA9554PWR_Init(0x00);
  Backlight_Init();
  LCD_Init();
  Touch_Init();
  Set_Backlight(cfg.brightness);
}

// push the Canvas framebuffer to the panel
extern "C" void panelPushNative(uint16_t* buf, int w, int h) {
  LCD_addWindow(0, 0, w - 1, h - 1, buf);
}

// poll CST816 touch -> a Canvas TouchEvent. Returns true if there's an event.
bool st77916TouchRead(TouchEvent& e) {
  Touch_Loop();
  if (touch_data.points == 0) return false;
  e.x = touch_data.x; e.y = touch_data.y; e.type = 1;   // treat as "down"
  touch_data.points = 0;
  return true;
}
#endif // ACTIVE_BOARD == 1
