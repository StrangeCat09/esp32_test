#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include <LovyanGFX.hpp>

#include "WiFiSetup.h"

const char* TIME_ZONE = "KST-9";
const char* NTP_SERVER1 = "pool.ntp.org";
const char* NTP_SERVER2 = "time.google.com";

const int PIN_SCLK = 4;
const int PIN_MOSI = 6;
const int PIN_DC   = 10;
const int PIN_CS   = 7;
const int PIN_RST  = 3;
const int PIN_BL   = -1;

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 _panel;
  lgfx::Bus_SPI      _bus;
  lgfx::Light_PWM    _light;

public:
  LGFX(void) {
    {
      auto cfg = _bus.config();
      cfg.spi_host    = SPI2_HOST;
      cfg.spi_mode    = 0;
      cfg.freq_write  = 40000000;
      cfg.freq_read   = 16000000;
      cfg.spi_3wire   = true;
      cfg.use_lock    = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk    = PIN_SCLK;
      cfg.pin_mosi    = PIN_MOSI;
      cfg.pin_miso    = -1;
      cfg.pin_dc      = PIN_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs          = PIN_CS;
      cfg.pin_rst         = PIN_RST;
      cfg.pin_busy        = -1;
      cfg.panel_width     = 240;
      cfg.panel_height    = 240;
      cfg.offset_x        = 0;
      cfg.offset_y        = 0;
      cfg.offset_rotation = 0;
      cfg.readable        = false;
      cfg.invert          = true;
      cfg.rgb_order       = false;
      cfg.dlen_16bit      = false;
      cfg.bus_shared      = false;
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = PIN_BL;
      cfg.invert      = false;
      cfg.freq        = 44100;
      cfg.pwm_channel = 0;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    setPanel(&_panel);
  }
};

LGFX lcd;
LGFX_Sprite canvas(&lcd);

const int CX = 120;
const int CY = 120;
const int R  = 118;

const uint32_t COLOR_BG     = TFT_BLACK;
const uint32_t COLOR_FACE   = 0x10A2;
const uint32_t COLOR_TICK   = TFT_WHITE;
const uint32_t COLOR_HOUR   = TFT_WHITE;
const uint32_t COLOR_MINUTE = TFT_LIGHTGREY;
const uint32_t COLOR_SECOND = TFT_RED;

void polarToXY(float angleDeg, float length, float &x, float &y) {
  float rad = (angleDeg - 90.0f) * DEG_TO_RAD;
  x = CX + cosf(rad) * length;
  y = CY + sinf(rad) * length;
}

void showMessage(const char* line1, const char* line2 = "") {
  lcd.fillScreen(COLOR_BG);
  lcd.setTextColor(TFT_WHITE);
  lcd.setTextDatum(middle_center);
  lcd.setFont(&fonts::Font2);
  lcd.drawString(line1, CX, CY - 10);
  lcd.drawString(line2, CX, CY + 10);
}

void drawFace() {
  canvas.fillScreen(COLOR_BG);
  canvas.fillCircle(CX, CY, R, COLOR_FACE);
  canvas.drawCircle(CX, CY, R, COLOR_TICK);

  for (int i = 0; i < 60; i++) {
    float x0, y0, x1, y1;
    float angle = i * 6.0f;
    if (i % 5 == 0) {
      polarToXY(angle, R - 4,  x0, y0);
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

void drawHand(float angle, float length, float tail,
              float widthBase, float widthTip, uint32_t color) {
  float xt, yt, xe, ye;
  polarToXY(angle + 180.0f, tail, xt, yt);
  polarToXY(angle, length, xe, ye);
  canvas.drawWedgeLine(xt, yt, xe, ye, widthBase, widthTip, color);
}

void setup() {
  Serial.begin(115200);

  lcd.init();
  lcd.setBrightness(200);

  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    Serial.println("메모리 부족: 8비트 색상으로 전환");
    canvas.setColorDepth(8);
    canvas.createSprite(240, 240);
  }

  wifiSetupBegin(lcd);

  showMessage("Time Sync...", "NTP");
  configTzTime(TIME_ZONE, NTP_SERVER1, NTP_SERVER2);
  unsigned long t0 = millis();
  while (time(nullptr) < 1700000000 && millis() - t0 < 10000) {
    delay(200);
  }
  Serial.println(time(nullptr) >= 1700000000 ? "시간 동기화 완료" : "시간 동기화 대기 중 (계속 시도)");
}

void loop() {
  wifiSetupButton();

  if (time(nullptr) < 1700000000) {
    showMessage("Time Sync...", "NTP blocked?");
    delay(500);
    return;
  }

  struct timeval tv;
  gettimeofday(&tv, nullptr);
  struct tm now;
  localtime_r(&tv.tv_sec, &now);

  float second = now.tm_sec + tv.tv_usec / 1000000.0f;
  float minute = now.tm_min + second / 60.0f;
  float hour   = (now.tm_hour % 12) + minute / 60.0f;

  float secAngle  = second * 6.0f;
  float minAngle  = minute * 6.0f;
  float hourAngle = hour * 30.0f;

  drawFace();
  drawHand(hourAngle, 55, 10, 5, 3, COLOR_HOUR);
  drawHand(minAngle,  85, 12, 4, 2, COLOR_MINUTE);
  drawHand(secAngle,  98, 20, 1.5, 1, COLOR_SECOND);
  canvas.fillCircle(CX, CY, 6, COLOR_SECOND);
  canvas.fillCircle(CX, CY, 2, COLOR_BG);

  canvas.pushSprite(0, 0);

  static int lastSec = -1;
  if (now.tm_sec != lastSec) {
    lastSec = now.tm_sec;
    Serial.printf("%02d:%02d:%02d\n", now.tm_hour, now.tm_min, now.tm_sec);
  }
}
