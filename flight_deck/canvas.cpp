// canvas.cpp — framebuffer-backed Canvas HAL. Primitives ported from the
// original sketch's fb* routines. Panel init/flush uses Arduino_GFX.
#include "canvas.h"
#include "common.h"
#include "build_config.h"
#if USE_ARDUINO_GFX
#include <Arduino_GFX_Library.h>
#include "Arduino_GC9B72.h"   // sketch-local driver: 2.1" 360x360 round panel
#endif
#include "font5x7.h"     // copy font5x7.h from the original sketch into this folder

Canvas canvas;

// Native-panel hooks (strong defs live in a board_*.cpp, e.g. board_st77916.cpp).
extern "C" void panelInitNative();

// native i80 hub-panel driver (board_hub_i80.cpp) - hardware-timed bus for
// the 3.5" parallel panel; Arduino_GFX's LCD bus is unavailable on core 3.x
extern bool hubI80Init(const BoardProfile& p);
extern void hubI80Push(uint16_t* fb, int w, int h);

#if USE_ARDUINO_GFX
// ---------------- panel construction ----------------
// Builds the Arduino_GFX device for a profile. The 3.5" hub board is 16-bit
// PARALLEL (Arduino_ESP32PAR16). SPI panels use Arduino_ESP32SPI. NOTE: profile
// for ST77916 is the QSPI panel — bridge it to the existing esp_lcd_st77916
// driver (LCD_addWindow) instead of Arduino_GFX. GC9B72 init: verify on a unit.
static Arduino_GFX* makeGfx(const BoardProfile& p) {
  uint8_t r = p.rot / 90;
  if (p.bus == BUS_PAR16) {
    // 16-bit 8080 parallel: DC, CS, WR, RD, D0..D15
#if 0  // LCD_CAM bus class needs esp32 core 2.x - not available on core 3.x
    // S3 LCD_CAM peripheral: hardware-timed bus + DMA - far cleaner signal
    // edges than bit-banged GPIO, which matters on jumper-wire builds.
    Arduino_DataBus* bus = new Arduino_ESP32LCD16(
      p.dc, p.cs, p.wr, p.rd,
      HUB_D16[0],  HUB_D16[1],  HUB_D16[2],  HUB_D16[3],
      HUB_D16[4],  HUB_D16[5],  HUB_D16[6],  HUB_D16[7],
      HUB_D16[8],  HUB_D16[9],  HUB_D16[10], HUB_D16[11],
      HUB_D16[12], HUB_D16[13], HUB_D16[14], HUB_D16[15]);
#else
    // Older Arduino_GFX without the LCD_CAM bus: bit-banged fallback.
    // UPDATE "GFX Library for Arduino" in Library Manager to get the
    // hardware-timed bus (cleaner picture on jumper wiring).
    Arduino_DataBus* bus = new Arduino_ESP32PAR16(
      p.dc, p.cs, p.wr, p.rd,
      HUB_D16[0],  HUB_D16[1],  HUB_D16[2],  HUB_D16[3],
      HUB_D16[4],  HUB_D16[5],  HUB_D16[6],  HUB_D16[7],
      HUB_D16[8],  HUB_D16[9],  HUB_D16[10], HUB_D16[11],
      HUB_D16[12], HUB_D16[13], HUB_D16[14], HUB_D16[15]);
#endif
    switch (p.driver) {
      case DRV_ILI9486: return new Arduino_ILI9486(bus, p.rst, r, false);
      case DRV_ST7796:
      default:          return new Arduino_ST7796(bus, p.rst, r, false);
    }
  }
  // SPI panels
  Arduino_DataBus* bus = new Arduino_ESP32SPI(p.dc, p.cs, p.sck, p.mosi, GFX_NOT_DEFINED);
  switch (p.driver) {
    case DRV_ST7789: return new Arduino_ST7789(bus, p.rst, r, true, p.w, p.h);
    case DRV_ST7796: return new Arduino_ST7796(bus, p.rst, r, false);
    case DRV_GC9B72: return new Arduino_GC9B72(bus, p.rst, r, true, p.w, p.h);
    default:         return new Arduino_GC9A01(bus, p.rst, r, true);
  }
}
#endif // USE_ARDUINO_GFX

bool Canvas::begin(const BoardProfile& p) {
  w = p.w; h = p.h; shape = p.shape; driver = p.driver;
  buffered = p.psram;
  if (buffered) {
    fb = (uint16_t*) ps_malloc((size_t)w * h * 2);
    if (!fb) { buffered = false; }        // fall back to direct draw
  }
  // Which panel path we take is worth logging: the i80 path can fail at
  // runtime and silently fall through to Arduino_GFX's bit-banged parallel
  // bus, whose ragged edges look like a corrupt or repeating image.
  const bool wantI80 = (p.bus == BUS_PAR16 && p.driver == DRV_ST7796);
  const bool i80ok   = wantI80 && hubI80Init(p);
  if (p.driver == DRV_ST77916) {
    panelInitNative();       // native QSPI bring-up (board_st77916.cpp)
    panel = nullptr;         // flush() pushes via panelPushNative()
    Serial.printf("[canvas] path=native-ST77916 %dx%d rot%u\r\n", p.w, p.h, (unsigned)p.rot);
  }
  else if (i80ok) {
    hubI80 = true;           // hardware-timed i80 path (board_hub_i80.cpp)
    panel = nullptr;
    Serial.printf("[canvas] path=native-i80 %dx%d rot%u buffered=%d\r\n",
                  p.w, p.h, (unsigned)p.rot, (int)buffered);
  }
#if USE_ARDUINO_GFX
  else {
    if (wantI80)
      Serial.println("[canvas] WARNING hubI80Init FAILED -> bit-banged PAR16 fallback");
    Arduino_GFX* g = makeGfx(p);
    // parallel panel: cap the bus clock at 8 MHz - conservative for dupont
    // wiring (raise toward 20000000 later if the picture is clean)
    bool ok = g->begin(p.bus == BUS_PAR16 ? 8000000 : GFX_NOT_DEFINED);
    Serial.printf("[canvas] path=Arduino_GFX begin=%s %dx%d rot%u buffered=%d\r\n",
                  ok ? "OK" : "FAILED", p.w, p.h, (unsigned)p.rot, (int)buffered);
    g->fillScreen(C_BLACK);
    panel = g;
  }
#endif
  if (p.bl >= 0) { pinMode(p.bl, OUTPUT); digitalWrite(p.bl, HIGH); }
  return true;
}

// weak fallbacks; board_st77916.cpp provides strong overrides when that board is used
extern "C" __attribute__((weak)) void panelPushNative(uint16_t* buf, int w, int h) {}
extern "C" __attribute__((weak)) void panelInitNative() {}

void Canvas::flush() {
  if (!buffered || !fb) return;              // direct-draw modes already on-screen
  if (driver == DRV_ST77916) { panelPushNative(fb, w, h); return; }
  if (hubI80) { hubI80Push(fb, w, h); return; }
#if USE_ARDUINO_GFX
  ((Arduino_GFX*)panel)->draw16bitRGBBitmap(0, 0, fb, w, h);
#endif
}

// ---------------- primitives ----------------
inline void Canvas::pixel(int x, int y, uint16_t c) {
  if ((unsigned)x >= (unsigned)w || (unsigned)y >= (unsigned)h) return;
  if (buffered) fb[y * w + x] = c;
#if USE_ARDUINO_GFX
  else ((Arduino_GFX*)panel)->drawPixel(x, y, c);
#endif
}
void Canvas::fillScreen(uint16_t c) {
  if (buffered) { for (int i = 0; i < w*h; i++) fb[i] = c; }
#if USE_ARDUINO_GFX
  else ((Arduino_GFX*)panel)->fillScreen(c);
#endif
}
// copy a full-screen RGB565 image (map background from flash) into the frame
void Canvas::blit(const uint16_t* src, int sw, int sh) {
  if (!src || sw <= 0 || sh <= 0) return;
  const int ncol = (sw < w ? sw : w), nrow = (sh < h ? sh : h);
  if (buffered && fb) {
    if (sw == w && sh == h) { memcpy(fb, src, (size_t)w * h * 2); return; }  // exact fit
    if (ncol < w || nrow < h) fillScreen(C_BLACK);   // clear what the source cannot cover
    for (int y = 0; y < nrow; y++)
      memcpy(fb + (size_t)y * w, src + (size_t)y * sw, (size_t)ncol * 2);
    return;
  }
#if USE_ARDUINO_GFX
  ((Arduino_GFX*)panel)->draw16bitRGBBitmap(0, 0, (uint16_t*)src, ncol, nrow);
#endif
}
// blend two RGB565 pixels: fg over bg with alpha (0..255)
static inline uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t a) {
  uint32_t fr = (fg >> 11) & 31, fg6 = (fg >> 5) & 63, fb = fg & 31;
  uint32_t br = (bg >> 11) & 31, bg6 = (bg >> 5) & 63, bb = bg & 31;
  uint32_t r = (fr * a + br * (255 - a)) / 255;
  uint32_t g = (fg6 * a + bg6 * (255 - a)) / 255;
  uint32_t b = (fb * a + bb * (255 - a)) / 255;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// overlay: copy only non-black pixels (black = transparent, e.g. rain layer);
// with alpha < 255 the overlay is blended so the ground map shows through
void Canvas::blitOver(const uint16_t* src, int sw, int sh, uint8_t alpha) {
  if (!src || sw <= 0 || sh <= 0) return;
  const int ncol = (sw < w ? sw : w), nrow = (sh < h ? sh : h);
  if (buffered && fb) {
    for (int y = 0; y < nrow; y++) {
      const uint16_t* s = src + (size_t)y * sw;
      uint16_t*       d = fb  + (size_t)y * w;
      if (alpha >= 255) { for (int x = 0; x < ncol; x++) if (s[x]) d[x] = s[x]; }
      else              { for (int x = 0; x < ncol; x++) if (s[x]) d[x] = blend565(s[x], d[x], alpha); }
    }
    return;
  }
  for (int y = 0; y < nrow; y++)
    for (int x = 0; x < ncol; x++)
      if (src[(size_t)y * sw + x]) pixel(x, y, src[(size_t)y * sw + x]);
}
void Canvas::hline(int x0, int x1, int y, uint16_t c) {
  if (x0 > x1) { int t=x0; x0=x1; x1=t; }
  for (int x=x0; x<=x1; x++) pixel(x, y, c);
}
void Canvas::line(int x0,int y0,int x1,int y1,uint16_t c){
  int dx=abs(x1-x0), dy=-abs(y1-y0), sx=x0<x1?1:-1, sy=y0<y1?1:-1, err=dx+dy;
  for(;;){ pixel(x0,y0,c); if(x0==x1&&y0==y1)break; int e2=2*err;
    if(e2>=dy){err+=dy;x0+=sx;} if(e2<=dx){err+=dx;y0+=sy;} }
}
void Canvas::fillRect(int x,int y,int ww,int hh,uint16_t c){
  for(int j=0;j<hh;j++) hline(x, x+ww-1, y+j, c);
}
void Canvas::rect(int x,int y,int ww,int hh,uint16_t c){
  hline(x,x+ww-1,y,c); hline(x,x+ww-1,y+hh-1,c);
  for(int j=0;j<hh;j++){ pixel(x,y+j,c); pixel(x+ww-1,y+j,c); }
}
void Canvas::circle(int cx,int cy,int r,uint16_t c){
  int x=r,y=0,err=1-x;
  while(x>=y){
    pixel(cx+x,cy+y,c);pixel(cx+y,cy+x,c);pixel(cx-y,cy+x,c);pixel(cx-x,cy+y,c);
    pixel(cx-x,cy-y,c);pixel(cx-y,cy-x,c);pixel(cx+y,cy-x,c);pixel(cx+x,cy-y,c);
    y++; if(err<0) err+=2*y+1; else { x--; err+=2*(y-x)+1; }
  }
}
void Canvas::fillCircle(int cx,int cy,int r,uint16_t c){
  for(int y=-r;y<=r;y++){ int xx=(int)sqrtf((float)(r*r-y*y)); hline(cx-xx,cx+xx,cy+y,c); }
}
void Canvas::fillTri(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c){
  if(y0>y1){int t;t=y0;y0=y1;y1=t;t=x0;x0=x1;x1=t;}
  if(y1>y2){int t;t=y1;y1=y2;y2=t;t=x1;x1=x2;x2=t;}
  if(y0>y1){int t;t=y0;y0=y1;y1=t;t=x0;x0=x1;x1=t;}
  for(int y=y0;y<=y2;y++){
    bool upper = y<y1;
    int a=x0+(x2-x0)*(y-y0)/(y2-y0==0?1:y2-y0);
    int b = upper ? x0+(x1-x0)*(y-y0)/(y1-y0==0?1:y1-y0)
                  : x1+(x2-x1)*(y-y1)/(y2-y1==0?1:y2-y1);
    hline(a,b,y,c);
  }
}
void Canvas::ch(int x,int y,char c,uint16_t col,int sz){
  if(c<32||c>126) c='?';
  const uint8_t* g=&FONT5X7[c-32][0];
  for(int col5=0;col5<5;col5++){ uint8_t bits=g[col5];
    for(int row=0;row<7;row++) if(bits&(1<<row)) fillRect(x+col5*sz,y+row*sz,sz,sz,col);
  }
}
void Canvas::text(int x,int y,const char* s,uint16_t col,int sz){
  for(; *s; s++){ ch(x,y,*s,col,sz); x += 6*sz; }
}
void Canvas::textC(int cx,int y,const char* s,uint16_t col,int sz){
  int wpx = (int)strlen(s)*6*sz; text(cx-wpx/2, y, s, col, sz);
}
