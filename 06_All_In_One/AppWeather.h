#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include "Common.h"

namespace weather {

const unsigned long REFRESH_MS = 10UL * 60UL * 1000UL;
const float TEMP_MIN = -10.0f, TEMP_MAX = 40.0f;

struct City { const char* name; double lat; double lon; };
const City CITIES[] = {
  {"BUSAN",   35.1796, 129.0756},
  {"SEOUL",   37.5665, 126.9780},
  {"JEJU",    33.4996, 126.5312},
  {"DAEJEON", 36.3504, 127.3845},
};
const int CITIES_LEN = sizeof(CITIES) / sizeof(CITIES[0]);

struct Weather {
  bool  ok = false;
  float temp, feels, tMax, tMin, wind;
  int   humidity, code;
  bool  isDay;
  char  updated[6] = "--:--";
};
Weather wx[CITIES_LEN];
unsigned long fetchedAt[CITIES_LEN] = {0};
int cityIdx = 0;
volatile bool fetchBusy = false, dirty = true;
volatile int fetchCity = -1;
unsigned long lastTry = 0;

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

void fetchTask(void*) {
  int ci = fetchCity;
  const City& city = CITIES[ci];
  String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(city.lat, 4) +
               "&longitude=" + String(city.lon, 4) +
               "&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,is_day"
               "&daily=temperature_2m_max,temperature_2m_min&timezone=Asia%2FSeoul&forecast_days=1";
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  if (http.begin(client, url)) {
    int code = http.GET();
    if (code == 200) {
      String payload = http.getString();
      JsonDocument doc;
      if (!deserializeJson(doc, payload)) {
        Weather w;
        JsonObject cur = doc["current"];
        w.temp     = cur["temperature_2m"];
        w.feels    = cur["apparent_temperature"];
        w.humidity = cur["relative_humidity_2m"];
        w.code     = cur["weather_code"];
        w.wind     = cur["wind_speed_10m"];
        w.isDay    = cur["is_day"] == 1;
        w.tMax     = doc["daily"]["temperature_2m_max"][0];
        w.tMin     = doc["daily"]["temperature_2m_min"][0];
        w.ok       = true;
        struct tm ti;
        if (getLocalTime(&ti, 0)) snprintf(w.updated, sizeof(w.updated), "%02d:%02d", ti.tm_hour, ti.tm_min);
        wx[ci] = w;
        fetchedAt[ci] = millis();
        Serial.printf("[WX] %s %.1fC code %d\n", city.name, w.temp, w.code);
      }
    } else {
      Serial.printf("[WX] HTTP %d\n", code);
    }
    http.end();
  }
  dirty = true;
  fetchBusy = false; netBusy = false;
  vTaskDelete(NULL);
}

void startFetch() {
  if (fetchBusy || netBusy || WiFi.status() != WL_CONNECTED) return;
  fetchBusy = true; netBusy = true;
  fetchCity = cityIdx;
  lastTry = millis();
  xTaskCreate(fetchTask, "weather", 12288, NULL, 1, NULL);
}

void drawCloud(int x, int y, uint16_t col) {
  canvas.fillCircle(x - 12, y + 4, 10, col);
  canvas.fillCircle(x + 2,  y - 4, 14, col);
  canvas.fillCircle(x + 15, y + 4, 10, col);
  canvas.fillRect(x - 12, y + 4, 27, 10, col);
}

void drawWeatherIcon(int x, int y, int code, bool isDay) {
  uint16_t sun = canvas.color565(255, 200, 0), cloud = canvas.color565(200, 200, 210);
  uint16_t dark = canvas.color565(120, 120, 135), rain = canvas.color565(80, 170, 255);
  if (code <= 2) {
    if (isDay) {
      for (int a = 0; a < 360; a += 45) {
        float r = a * DEG_TO_RAD;
        canvas.drawWideLine(x + cosf(r) * 15, y + sinf(r) * 15, x + cosf(r) * 22, y + sinf(r) * 22, 2, sun);
      }
      canvas.fillCircle(x, y, 11, sun);
    } else {
      canvas.fillCircle(x, y, 13, canvas.color565(240, 230, 160));
      canvas.fillCircle(x + 7, y - 5, 11, TFT_BLACK);
    }
    if (code >= 1) drawCloud(x + 8, y + 8, cloud);
  } else if (code <= 48) {
    drawCloud(x, y, code == 3 ? cloud : dark);
    if (code > 3) for (int i = 0; i < 3; i++) canvas.drawFastHLine(x - 18, y + 20 + i * 5, 36, dark);
  } else if (code <= 67 || (code >= 80 && code <= 82)) {
    drawCloud(x, y - 4, dark);
    for (int i = -1; i <= 1; i++) canvas.drawWideLine(x + i * 10, y + 14, x + i * 10 - 4, y + 24, 1.5, rain);
  } else if (code <= 86) {
    drawCloud(x, y - 4, cloud);
    for (int i = -1; i <= 1; i++) canvas.fillCircle(x + i * 10, y + 20, 3, TFT_WHITE);
  } else {
    drawCloud(x, y - 4, dark);
    canvas.fillTriangle(x + 2, y + 8, x - 6, y + 22, x + 1, y + 20, sun);
    canvas.fillTriangle(x + 1, y + 18, x + 8, y + 18, x - 3, y + 30, sun);
  }
}

uint16_t tempColor(float t) {
  float k = constrain((t - TEMP_MIN) / (TEMP_MAX - TEMP_MIN), 0.0f, 1.0f);
  uint8_t r, g, b;
  if (k < 0.33f)      { float f = k / 0.33f;           r = 0;        g = 120 + 135 * f; b = 255 - 155 * f; }
  else if (k < 0.66f) { float f = (k - 0.33f) / 0.33f; r = 255 * f;  g = 255;           b = 100 - 100 * f; }
  else                { float f = (k - 0.66f) / 0.34f; r = 255;      g = 255 - 200 * f; b = 0; }
  return canvas.color565(r, g, b);
}

float tempToAngle(float t) {
  float k = constrain((t - TEMP_MIN) / (TEMP_MAX - TEMP_MIN), 0.0f, 1.0f);
  return 135.0f + k * 270.0f;
}

void draw() {
  const Weather& w = wx[cityIdx];
  canvas.fillScreen(TFT_BLACK);
  for (float t = TEMP_MIN; t < TEMP_MAX; t += 0.5f) {
    float a = tempToAngle(t);
    canvas.fillArc(CX, CY, 117, 106, a, a + 3, canvas.color565(35, 35, 40));
  }
  if (w.ok) {
    float end = tempToAngle(w.temp);
    for (float t = TEMP_MIN; t <= w.temp && t < TEMP_MAX; t += 0.5f) {
      float a = tempToAngle(t);
      canvas.fillArc(CX, CY, 117, 106, a, min(a + 3.0f, end + 0.1f), tempColor(t));
    }
    float r = end * DEG_TO_RAD;
    canvas.fillCircle(CX + cosf(r) * 111.5f, CY + sinf(r) * 111.5f, 7, TFT_WHITE);
    canvas.fillCircle(CX + cosf(r) * 111.5f, CY + sinf(r) * 111.5f, 4, tempColor(w.temp));
  }
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(canvas.color565(130, 130, 140));
  for (int t = (int)TEMP_MIN; t <= (int)TEMP_MAX; t += 10) {
    float r = tempToAngle(t) * DEG_TO_RAD;
    canvas.drawNumber(t, CX + cosf(r) * 96, CY + sinf(r) * 96);
  }
  canvas.setFont(&fonts::FreeSansBold9pt7b);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(CITIES[cityIdx].name, CX, 36);

  if (!w.ok) {
    canvas.setTextColor(canvas.color565(255, 90, 90));
    canvas.drawString("Loading...", CX, CY);
    canvas.pushSprite(0, 0);
    return;
  }
  drawWeatherIcon(CX, 70, w.code, w.isDay);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(canvas.color565(200, 200, 210));
  canvas.drawString(weatherText(w.code), CX, 104);

  canvas.setFont(&fonts::FreeSansBold24pt7b);
  canvas.setTextColor(tempColor(w.temp));
  String t = String(w.temp, 1);
  int tw = canvas.textWidth(t);
  canvas.drawString(t, CX - 6, 136);
  canvas.drawCircle(CX - 6 + tw / 2 + 7, 122, 4, tempColor(w.temp));
  canvas.drawCircle(CX - 6 + tw / 2 + 7, 122, 3, tempColor(w.temp));

  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString("Feels " + String(w.feels, 1) + "C", CX, 165);
  canvas.setTextColor(canvas.color565(255, 120, 100));
  canvas.drawString("H " + String(w.tMax, 0) + "C", CX - 28, 183);
  canvas.setTextColor(canvas.color565(110, 170, 255));
  canvas.drawString("L " + String(w.tMin, 0) + "C", CX + 28, 183);
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(canvas.color565(150, 200, 255));
  canvas.drawString(String(w.humidity) + "%  " + String(w.wind, 1) + "km/h", CX, 202);
  canvas.setTextColor(canvas.color565(110, 110, 120));
  canvas.drawString(String("upd ") + w.updated, CX, 214);
  canvas.pushSprite(0, 0);
}

bool needFetch() {
  if (!wx[cityIdx].ok) return millis() - lastTry > 30000UL || lastTry == 0;
  return millis() - fetchedAt[cityIdx] > REFRESH_MS;
}

void begin() {
  dirty = true;
  if (needFetch()) startFetch();
}

void loop() {
  if (!fetchBusy && needFetch()) startFetch();
  if (dirty) { dirty = false; draw(); }
}

void button() {
  cityIdx = (cityIdx + 1) % CITIES_LEN;
  lastTry = 0;
  dirty = true;
  if (needFetch()) startFetch();
}

void end() {}

}
