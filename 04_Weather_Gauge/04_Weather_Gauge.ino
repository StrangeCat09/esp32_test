#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <LovyanGFX.hpp>
#include <time.h>

#include "WiFiSetup.h"

const int PIN_SCLK = 4;
const int PIN_MOSI = 6;
const int PIN_DC   = 10;
const int PIN_CS   = 7;
const int PIN_RST  = 3;
const int PIN_BTN  = 9;

const unsigned long REFRESH_MS = 10UL * 60UL * 1000UL;
const float TEMP_MIN = -10.0f;
const float TEMP_MAX = 40.0f;

struct City { const char* name; double lat; double lon; };
const City CITIES[] = {
  {"BUSAN", 35.1796, 129.0756},
  {"SEOUL", 37.5665, 126.9780},
  {"JEJU", 33.4996, 126.5312},
  {"DAEJEON", 36.3504, 127.3845},
};
const int CITIES_LEN = sizeof(CITIES) / sizeof(CITIES[0]);

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 _panel;
  lgfx::Bus_SPI      _bus;
public:
  LGFX(void) {
    {
      auto cfg = _bus.config();
      cfg.spi_host    = SPI2_HOST;
      cfg.spi_mode    = 0;
      cfg.freq_write  = 40000000;
      cfg.spi_3wire   = true;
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
      cfg.pin_cs       = PIN_CS;
      cfg.pin_rst      = PIN_RST;
      cfg.panel_width  = 240;
      cfg.panel_height = 240;
      cfg.readable     = false;
      cfg.invert       = true;
      _panel.config(cfg);
    }
    setPanel(&_panel);
  }
};

LGFX lcd;

const int CX = 120, CY = 120;

struct Weather {
  bool  ok = false;
  float temp, feels, tMax, tMin, wind;
  int   humidity, code;
  bool  isDay;
  char  updated[6] = "--:--";
};
Weather wx;
int cityIdx = 0;
unsigned long lastFetch = 0;

const char* weatherText(int c) {
  if (c == 0)  return "Clear";
  if (c <= 2)  return "Partly Cloudy";
  if (c == 3)  return "Cloudy";
  if (c <= 48) return "Fog";
  if (c <= 57) return "Drizzle";
  if (c <= 67) return "Rain";
  if (c <= 77) return "Snow";
  if (c <= 82) return "Showers";
  if (c <= 86) return "Snow Showers";
  return "Thunderstorm";
}

bool fetchWeather() {
  const City& city = CITIES[cityIdx];
  String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(city.lat, 4) +
               "&longitude=" + String(city.lon, 4) +
               "&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,is_day"
               "&daily=temperature_2m_max,temperature_2m_min&timezone=Asia%2FSeoul&forecast_days=1";

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    Serial.printf("[WX] HTTP %d\n", code);
    http.end();
    return false;
  }
  String payload = http.getString();
  http.end();

  JsonDocument doc;
  if (deserializeJson(doc, payload)) { Serial.println("[WX] JSON error"); return false; }

  JsonObject cur = doc["current"];
  wx.temp     = cur["temperature_2m"];
  wx.feels    = cur["apparent_temperature"];
  wx.humidity = cur["relative_humidity_2m"];
  wx.code     = cur["weather_code"];
  wx.wind     = cur["wind_speed_10m"];
  wx.isDay    = cur["is_day"] == 1;
  wx.tMax     = doc["daily"]["temperature_2m_max"][0];
  wx.tMin     = doc["daily"]["temperature_2m_min"][0];
  wx.ok       = true;

  struct tm ti;
  if (getLocalTime(&ti, 0)) snprintf(wx.updated, sizeof(wx.updated), "%02d:%02d", ti.tm_hour, ti.tm_min);

  Serial.printf("[WX] %s %.1fC (feels %.1f) %d%% code %d wind %.1f\n",
                city.name, wx.temp, wx.feels, wx.humidity, wx.code, wx.wind);
  return true;
}

void drawCloud(int x, int y, uint16_t col) {
  lcd.fillCircle(x - 12, y + 4, 10, col);
  lcd.fillCircle(x + 2,  y - 4, 14, col);
  lcd.fillCircle(x + 15, y + 4, 10, col);
  lcd.fillRect(x - 12, y + 4, 27, 10, col);
}

void drawWeatherIcon(int x, int y, int code, bool isDay) {
  uint16_t sun   = lcd.color565(255, 200, 0);
  uint16_t cloud = lcd.color565(200, 200, 210);
  uint16_t dark  = lcd.color565(120, 120, 135);
  uint16_t rain  = lcd.color565(80, 170, 255);

  if (code <= 2) {
    if (isDay) {
      for (int a = 0; a < 360; a += 45) {
        float r = a * DEG_TO_RAD;
        lcd.drawWideLine(x + cosf(r) * 15, y + sinf(r) * 15, x + cosf(r) * 22, y + sinf(r) * 22, 2, sun);
      }
      lcd.fillCircle(x, y, 11, sun);
    } else {
      lcd.fillCircle(x, y, 13, lcd.color565(240, 230, 160));
      lcd.fillCircle(x + 7, y - 5, 11, TFT_BLACK);
    }
    if (code >= 1) drawCloud(x + 8, y + 8, cloud);
  } else if (code == 3 || code <= 48) {
    drawCloud(x, y, code == 3 ? cloud : dark);
    if (code > 3) for (int i = 0; i < 3; i++) lcd.drawFastHLine(x - 18, y + 20 + i * 5, 36, dark);
  } else if (code <= 67 || (code >= 80 && code <= 82)) {
    drawCloud(x, y - 4, dark);
    for (int i = -1; i <= 1; i++) lcd.drawWideLine(x + i * 10, y + 14, x + i * 10 - 4, y + 24, 1.5, rain);
  } else if (code <= 86) {
    drawCloud(x, y - 4, cloud);
    for (int i = -1; i <= 1; i++) lcd.fillCircle(x + i * 10, y + 20, 3, TFT_WHITE);
  } else {
    drawCloud(x, y - 4, dark);
    lcd.fillTriangle(x + 2, y + 8, x - 6, y + 22, x + 1, y + 20, sun);
    lcd.fillTriangle(x + 1, y + 18, x + 8, y + 18, x - 3, y + 30, sun);
  }
}

uint16_t tempColor(float t) {
  float k = (t - TEMP_MIN) / (TEMP_MAX - TEMP_MIN);
  k = constrain(k, 0.0f, 1.0f);
  uint8_t r, g, b;
  if (k < 0.33f)      { float f = k / 0.33f;          r = 0;               g = 120 + 135 * f; b = 255 - 155 * f; }
  else if (k < 0.66f) { float f = (k - 0.33f) / 0.33f; r = 255 * f;        g = 255;           b = 100 - 100 * f; }
  else                { float f = (k - 0.66f) / 0.34f; r = 255;            g = 255 - 200 * f; b = 0; }
  return lcd.color565(r, g, b);
}

float tempToAngle(float t) {
  float k = constrain((t - TEMP_MIN) / (TEMP_MAX - TEMP_MIN), 0.0f, 1.0f);
  return 135.0f + k * 270.0f;
}

void drawScreen() {
  lcd.startWrite();
  lcd.fillScreen(TFT_BLACK);

  for (float t = TEMP_MIN; t < TEMP_MAX; t += 0.5f) {
    float a = tempToAngle(t);
    lcd.fillArc(CX, CY, 117, 106, a, a + 3, lcd.color565(35, 35, 40));
  }
  if (wx.ok) {
    float end = tempToAngle(wx.temp);
    for (float t = TEMP_MIN; t <= wx.temp && t < TEMP_MAX; t += 0.5f) {
      float a = tempToAngle(t);
      lcd.fillArc(CX, CY, 117, 106, a, min(a + 3.0f, end + 0.1f), tempColor(t));
    }

    float r = end * DEG_TO_RAD;
    lcd.fillCircle(CX + cosf(r) * 111.5f, CY + sinf(r) * 111.5f, 7, TFT_WHITE);
    lcd.fillCircle(CX + cosf(r) * 111.5f, CY + sinf(r) * 111.5f, 4, tempColor(wx.temp));
  }

  lcd.setFont(&fonts::Font0);
  lcd.setTextDatum(middle_center);
  lcd.setTextColor(lcd.color565(130, 130, 140));
  for (int t = (int)TEMP_MIN; t <= (int)TEMP_MAX; t += 10) {
    float r = tempToAngle(t) * DEG_TO_RAD;
    lcd.drawNumber(t, CX + cosf(r) * 96, CY + sinf(r) * 96);
  }

  lcd.setFont(&fonts::FreeSansBold9pt7b);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString(CITIES[cityIdx].name, CX, 36);

  if (!wx.ok) {
    lcd.setTextColor(lcd.color565(255, 90, 90));
    lcd.drawString("Loading...", CX, CY);
    lcd.endWrite();
    return;
  }

  drawWeatherIcon(CX, 70, wx.code, wx.isDay);
  lcd.setFont(&fonts::Font2);
  lcd.setTextColor(lcd.color565(200, 200, 210));
  lcd.drawString(weatherText(wx.code), CX, 104);

  lcd.setFont(&fonts::FreeSansBold24pt7b);
  lcd.setTextColor(tempColor(wx.temp));
  String t = String(wx.temp, 1);
  int w = lcd.textWidth(t);
  lcd.drawString(t, CX - 6, 136);
  lcd.drawCircle(CX - 6 + w / 2 + 7, 122, 4, tempColor(wx.temp));
  lcd.drawCircle(CX - 6 + w / 2 + 7, 122, 3, tempColor(wx.temp));

  lcd.setFont(&fonts::Font2);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString("Feels " + String(wx.feels, 1) + "C", CX, 165);
  lcd.setTextColor(lcd.color565(255, 120, 100));
  lcd.drawString("H " + String(wx.tMax, 0) + "C", CX - 28, 183);
  lcd.setTextColor(lcd.color565(110, 170, 255));
  lcd.drawString("L " + String(wx.tMin, 0) + "C", CX + 28, 183);

  lcd.setFont(&fonts::Font0);
  lcd.setTextColor(lcd.color565(150, 200, 255));
  lcd.drawString(String(wx.humidity) + "%  " + String(wx.wind, 1) + "km/h", CX, 202);
  lcd.setTextColor(lcd.color565(110, 110, 120));
  lcd.drawString(String("upd ") + wx.updated, CX, 214);

  lcd.endWrite();
}

void showMessage(const char* l1, const char* l2 = "") {
  lcd.fillScreen(TFT_BLACK);
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(middle_center);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString(l1, CX, CY - 12);
  lcd.setTextColor(TFT_CYAN);
  lcd.drawString(l2, CX, CY + 12);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);

  lcd.init();

  wifiSetupBegin(lcd, PIN_BTN);

  configTzTime("KST-9", "pool.ntp.org", "time.google.com");
  unsigned long t0 = millis();
  while (time(nullptr) < 1700000000 && millis() - t0 < 10000) delay(200);

  drawScreen();
  if (fetchWeather()) lastFetch = millis();
  drawScreen();
}

void loop() {

  int ev = wifiSetupButton();
  if (ev == BTN_SHORT) {
    cityIdx = (cityIdx + 1) % CITIES_LEN;
    wx.ok = false;
    drawScreen();
    if (fetchWeather()) lastFetch = millis();
    drawScreen();
  }
  if (ev == BTN_IP) drawScreen();

  unsigned long wait = wx.ok ? REFRESH_MS : 30000UL;
  if (millis() - lastFetch > wait) {
    lastFetch = millis();
    fetchWeather();
    drawScreen();
  }
  delay(20);
}
