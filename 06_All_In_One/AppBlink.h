#pragma once
#include "Common.h"

namespace blink {

const int SPEEDS[] = {1000, 500, 200};
int speedIdx = 0;
bool ledOn = false;
unsigned long lastToggle = 0;
int count = 0;

void draw() {
  canvas.fillScreen(TFT_BLACK);
  uint16_t on  = canvas.color565(60, 150, 255);
  uint16_t off = canvas.color565(25, 35, 55);

  if (ledOn) {
    for (int r = 80; r > 50; r -= 6) {
      uint8_t k = (80 - r) * 3;
      canvas.fillCircle(CX, CY - 10, r, canvas.color565(k / 4, k / 2, k));
    }
  }
  canvas.fillCircle(CX, CY - 10, 48, ledOn ? on : off);
  canvas.fillCircle(CX - 15, CY - 25, 12, ledOn ? canvas.color565(200, 230, 255) : canvas.color565(45, 55, 75));

  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString("GPIO8  LED", CX, 28);
  canvas.setTextColor(ledOn ? on : TFT_DARKGREY);
  canvas.drawString(ledOn ? "ON" : "OFF", CX, CY + 58);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString(String("delay(") + SPEEDS[speedIdx] + ")", CX, CY + 80);
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(TFT_DARKGREY);
  canvas.drawString(String("toggle ") + count, CX, CY + 100);
  canvas.pushSprite(0, 0);
}

void begin() {
  pinMode(PIN_LED, OUTPUT);
  lastToggle = millis();
  draw();
}

void loop() {
  if (millis() - lastToggle >= (unsigned long)SPEEDS[speedIdx]) {
    lastToggle = millis();
    ledOn = !ledOn;
    count++;
    digitalWrite(PIN_LED, ledOn ? LOW : HIGH);
    draw();
  }
}

void button() {
  speedIdx = (speedIdx + 1) % 3;
  draw();
}

void end() {
  ledOn = false;
  digitalWrite(PIN_LED, HIGH);
}

}
