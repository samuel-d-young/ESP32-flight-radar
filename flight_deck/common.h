// common.h — shared colours, RGB565 helpers, geo math. Flight Deck firmware.
#pragma once
#include <Arduino.h>
#include <math.h>

// ---- RGB565 ----
static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
#define C_BLACK  0x0000
#define C_WHITE  0xFFFF
#define C_RED    0xF800
#define C_GREEN  0x07E0
#define C_CYAN   0x07FF
#define C_YELLOW 0xFFE0
#define C_ORANGE 0xFD20
#define C_DGREY  0x39E7
#define C_GREY   0x7BEF

// linear interpolate two 565 colours (t 0..1)
static inline uint16_t lerp565(uint16_t a, uint16_t b, float t) {
  int ar=(a>>11)&0x1F, ag=(a>>5)&0x3F, ab=a&0x1F;
  int br=(b>>11)&0x1F, bg=(b>>5)&0x3F, bb=b&0x1F;
  int r=ar+(int)((br-ar)*t), g=ag+(int)((bg-ag)*t), bl=ab+(int)((bb-ab)*t);
  return (r<<11)|(g<<5)|bl;
}

// ---- geo ----
static inline float toRad(float d){ return d * PI / 180.0f; }
static inline float toDeg(float r){ return r * 180.0f / PI; }
// great-circle distance in nautical miles
static inline float haversineNm(float la1,float lo1,float la2,float lo2){
  float dLat=toRad(la2-la1), dLon=toRad(lo2-lo1);
  float a=sinf(dLat/2)*sinf(dLat/2)+cosf(toRad(la1))*cosf(toRad(la2))*sinf(dLon/2)*sinf(dLon/2);
  return 3440.065f * 2.0f * atan2f(sqrtf(a), sqrtf(1-a));
}
static inline float calcBearing(float la1,float lo1,float la2,float lo2){
  float y=sinf(toRad(lo2-lo1))*cosf(toRad(la2));
  float x=cosf(toRad(la1))*sinf(toRad(la2))-sinf(toRad(la1))*cosf(toRad(la2))*cosf(toRad(lo2-lo1));
  float b=toDeg(atan2f(y,x)); return b<0?b+360.0f:b;
}
