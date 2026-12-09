#include <WiFi.h>
#include <Preferences.h>
#include <time.h>
#include "WiFiSetup.h"
#include "Common.h"
#include "AppBlink.h"
#include "AppClock.h"
#include "AppRadar.h"
#include "AppWeather.h"
#include "AppEye.h"

struct App {
  const char* num;
  const char* name;
  const char* hint;
  void (*begin)();
  void (*loop)();
  void (*button)();
  void (*end)();
};

App apps[] = {
  {"01", "LED BLINK", "Press: speed",   blink::begin,    blink::loop,    blink::button,    blink::end},
  {"02", "CLOCK",     "Press: date",    clockapp::begin, clockapp::loop, clockapp::button, clockapp::end},
  {"03", "RADAR",     "Press: airport", radar::begin,    radar::loop,    radar::button,    radar::end},
  {"04", "WEATHER",   "Press: city",    weather::begin,  weather::loop,  weather::button,  weather::end},
  {"05", "ROBOT EYE", "Press: mood",    eye::begin,      eye::loop,      eye::button,      eye::end},
};
const int APP_COUNT = sizeof(apps) / sizeof(apps[0]);
int cur = 0;

void showAppTitle(int i) {
  canvas.fillScreen(TFT_BLACK);
  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::Font7);
  canvas.setTextColor(canvas.color565(0, 200, 120));
  canvas.drawString(apps[i].num, CX, CY - 30);
  canvas.setFont(&fonts::FreeSansBold12pt7b);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(apps[i].name, CX, CY + 30);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_DARKGREY);
  canvas.drawString(apps[i].hint, CX, CY + 60);
  canvas.drawString("Hold: next", CX, CY + 78);

  for (int k = 0; k < APP_COUNT; k++) {
    int x = CX + (k - (APP_COUNT - 1) / 2.0f) * 16;
    if (k == i) canvas.fillCircle(x, 212, 5, canvas.color565(0, 200, 120));
    else        canvas.drawCircle(x, 212, 4, TFT_DARKGREY);
  }
  canvas.pushSprite(0, 0);
}

void switchTo(int i) {
  apps[cur].end();
  cur = (i + APP_COUNT) % APP_COUNT;
  Serial.printf("[APP] %s %s (free heap %u)\n", apps[cur].num, apps[cur].name, ESP.getFreeHeap());
  showAppTitle(cur);
  delay(900);
  Preferences p;
  p.begin("allinone", false);
  p.putInt("app", cur);
  p.end();
  apps[cur].begin();
}

void handleButton() {
  int ev = wifiSetupButton();
  if (ev == BTN_LONG)  switchTo(cur + 1);
  if (ev == BTN_SHORT) apps[cur].button();
  if (ev == BTN_IP)    apps[cur].begin();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  randomSeed(esp_random());

  lcd.init();

  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    canvas.setColorDepth(8);
    canvas.createSprite(240, 240);
  }

  wifiSetupBegin(lcd, PIN_BTN);
  configTzTime("KST-9", "pool.ntp.org", "time.google.com");

  Preferences p;
  p.begin("allinone", true);
  cur = constrain(p.getInt("app", 0), 0, APP_COUNT - 1);
  p.end();
  showAppTitle(cur);
  delay(900);
  apps[cur].begin();
}

void loop() {
  handleButton();
  apps[cur].loop();
  delay(1);
}
