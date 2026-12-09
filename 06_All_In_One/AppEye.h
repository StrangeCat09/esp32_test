#pragma once
#include "Common.h"

namespace eye {

enum Mood { NORMAL, HAPPY, ANGRY, SLEEPY, SURPRISED, MOOD_COUNT };
const char* MOOD_NAMES[] = {"NORMAL", "HAPPY", "ANGRY", "SLEEPY", "SURPRISED"};
Mood mood = NORMAL;

float lookX = 0, lookY = 0, targetX = 0, targetY = 0;
float blink = 0;
int   blinkDir = 0;
unsigned long nextLookAt = 0, nextBlinkAt = 0, moodChangedAt = 0;

uint16_t irisColor(Mood m) {
  switch (m) {
    case HAPPY:     return lcd.color565(255, 170, 0);
    case ANGRY:     return lcd.color565(230, 30, 30);
    case SLEEPY:    return lcd.color565(120, 90, 200);
    case SURPRISED: return lcd.color565(0, 220, 120);
    default:        return lcd.color565(0, 150, 255);
  }
}

void draw() {
  canvas.fillScreen(TFT_BLACK);
  canvas.fillCircle(CX, CY, 119, lcd.color565(235, 235, 240));

  int irisR  = (mood == SURPRISED) ? 48 : 62;
  int pupilR = (mood == SURPRISED) ? 12 : (mood == HAPPY ? 30 : 24);
  int ix = CX + (int)lookX, iy = CY + (int)lookY;
  uint16_t ic = irisColor(mood);
  canvas.fillCircle(ix, iy, irisR, ic);
  canvas.fillCircle(ix, iy, irisR - 10, canvas.color565(
      ((ic >> 11) & 0x1F) * 8 * 7 / 10, ((ic >> 5) & 0x3F) * 4 * 7 / 10, (ic & 0x1F) * 8 * 7 / 10));
  for (int a = 0; a < 360; a += 15) {
    float r = a * DEG_TO_RAD;
    canvas.drawLine(ix + cosf(r) * (pupilR + 4), iy + sinf(r) * (pupilR + 4),
                    ix + cosf(r) * (irisR - 3),  iy + sinf(r) * (irisR - 3), ic);
  }
  canvas.drawCircle(ix, iy, irisR, TFT_BLACK);
  canvas.fillCircle(ix, iy, pupilR, TFT_BLACK);
  canvas.fillCircle(ix - irisR / 3, iy - irisR / 3, 9, TFT_WHITE);
  canvas.fillCircle(ix + irisR / 4, iy + irisR / 4, 4, TFT_WHITE);

  int lidTop = 0, lidBottom = 0;
  if (mood == SLEEPY) lidTop = 95;
  if (mood == HAPPY)  lidBottom = 85;
  lidTop    = lidTop    + (int)((CY - lidTop) * blink);
  lidBottom = lidBottom + (int)((CY - lidBottom) * blink);
  if (lidTop > 0) {
    canvas.fillRect(0, 0, 240, lidTop, TFT_BLACK);
    canvas.fillEllipse(CX, lidTop, 140, 18, TFT_BLACK);
  }
  if (lidBottom > 0) {
    canvas.fillRect(0, 240 - lidBottom, 240, lidBottom, TFT_BLACK);
    if (mood == HAPPY && blink < 0.5f) canvas.fillEllipse(CX, 240 - lidBottom + 10, 130, 45, TFT_BLACK);
    else                               canvas.fillEllipse(CX, 240 - lidBottom, 140, 18, TFT_BLACK);
  }
  if (mood == ANGRY) {
    canvas.fillTriangle(0, 0, 240, 0, 240, 120, TFT_BLACK);
    canvas.fillTriangle(0, 0, 240, 120, 0, 55, TFT_BLACK);
  }
  if (millis() - moodChangedAt < 1500) {
    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.drawString(MOOD_NAMES[mood], CX, 225);
  }
  canvas.pushSprite(0, 0);
}

void update() {
  unsigned long now = millis();
  if (now > nextLookAt) {
    float range = (mood == SLEEPY) ? 20 : 45;
    targetX = random(-100, 101) / 100.0f * range;
    targetY = random(-100, 101) / 100.0f * range * 0.7f;
    if (random(4) == 0) { targetX = 0; targetY = 0; }
    nextLookAt = now + (mood == SLEEPY ? random(1500, 4000) : random(600, 2500));
  }
  float speed = (mood == SLEEPY) ? 0.05f : (mood == SURPRISED ? 0.4f : 0.2f);
  lookX += (targetX - lookX) * speed;
  lookY += (targetY - lookY) * speed;

  if (blinkDir == 0 && now > nextBlinkAt) blinkDir = 1;
  if (blinkDir != 0) {
    float bs = (mood == SLEEPY) ? 0.06f : 0.25f;
    blink += blinkDir * bs;
    if (blink >= 1) { blink = 1; blinkDir = -1; }
    if (blink <= 0) {
      blink = 0; blinkDir = 0;
      nextBlinkAt = now + random(2000, 6000);
      if (random(5) == 0) nextBlinkAt = now + 150;
    }
  }
}

void begin() {
  nextBlinkAt = millis() + 1500;
  moodChangedAt = millis();
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last < 20) return;
  last = millis();
  update();
  draw();
}

void button() {
  mood = (Mood)((mood + 1) % MOOD_COUNT);
  moodChangedAt = millis();
  nextLookAt = 0;
}

void end() {}

}
