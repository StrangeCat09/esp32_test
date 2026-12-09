#pragma once
#include <time.h>
#include <sys/time.h>
#include "Common.h"

namespace clockapp {

const int R = 118;
const uint32_t COLOR_FACE   = 0x10A2;
const uint32_t COLOR_TICK   = TFT_WHITE;
const uint32_t COLOR_HOUR   = TFT_WHITE;
const uint32_t COLOR_MINUTE = TFT_LIGHTGREY;
const uint32_t COLOR_SECOND = TFT_RED;
bool showDigital = false;

void drawFace() {
  canvas.fillScreen(TFT_BLACK);
  canvas.fillCircle(CX, CY, R, COLOR_FACE);
  canvas.drawCircle(CX, CY, R, COLOR_TICK);
  for (int i = 0; i < 60; i++) {
    float x0, y0, x1, y1;
    float angle = i * 6.0f;
    if (i % 5 == 0) {
      polarToXY(angle, R - 4, x0, y0);
      polarToXY(angle, R - 16, x1, y1);
      canvas.drawWideLine(x0, y0, x1, y1, 2, COLOR_TICK);
    } else {
      polarToXY(angle, R - 4, x0, y0);
      polarToXY(angle, R - 9, x1, y1);
      canvas.drawLine(x0, y0, x1, y1, COLOR_TICK);
    }
  }
  canvas.setFont(&fonts::Font4);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(COLOR_TICK);
  const char* labels[] = {"12", "3", "6", "9"};
  for (int i = 0; i < 4; i++) {
    float x, y;
    polarToXY(i * 90.0f, R - 32, x, y);
    canvas.drawString(labels[i], x, y);
  }
}

void drawHand(float angle, float length, float tail, float wBase, float wTip, uint32_t color) {
  float xt, yt, xe, ye;
  polarToXY(angle + 180.0f, tail, xt, yt);
  polarToXY(angle, length, xe, ye);
  canvas.drawWedgeLine(xt, yt, xe, ye, wBase, wTip, color);
}

void begin() {}

void loop() {
  static unsigned long lastFrame = 0;
  if (millis() - lastFrame < 33) return;
  lastFrame = millis();

  if (time(nullptr) < 1700000000) {
    showMessage("Time Sync...", "NTP");
    return;
  }
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  struct tm now;
  localtime_r(&tv.tv_sec, &now);

  float second = now.tm_sec + tv.tv_usec / 1000000.0f;
  float minute = now.tm_min + second / 60.0f;
  float hour   = (now.tm_hour % 12) + minute / 60.0f;

  drawFace();
  if (showDigital) {
    const char* W[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    char buf[16];
    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(TFT_CYAN);
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d", now.tm_hour, now.tm_min, now.tm_sec);
    canvas.drawString(buf, CX, CY + 40);
    canvas.setTextColor(TFT_LIGHTGREY);
    snprintf(buf, sizeof(buf), "%d/%d %s", now.tm_mon + 1, now.tm_mday, W[now.tm_wday]);
    canvas.drawString(buf, CX, CY - 40);
  }
  drawHand(hour * 30.0f,   55, 10, 5, 3, COLOR_HOUR);
  drawHand(minute * 6.0f,  85, 12, 4, 2, COLOR_MINUTE);
  drawHand(second * 6.0f,  98, 20, 1.5, 1, COLOR_SECOND);
  canvas.fillCircle(CX, CY, 6, COLOR_SECOND);
  canvas.fillCircle(CX, CY, 2, TFT_BLACK);
  canvas.pushSprite(0, 0);
}

void button() { showDigital = !showDigital; }
void end() {}

}
