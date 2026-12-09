#pragma once
#include "Common.h"

namespace myapp {

int count = 0;

void draw() {
  canvas.fillScreen(TFT_BLACK);
  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::Font4);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString("MY APP", CX, CY - 20);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString(String("button ") + count, CX, CY + 20);
  canvas.pushSprite(0, 0);
}

void begin()  { draw(); }
void loop()   { }
void button() { count++; draw(); }
void end()    { }

}
