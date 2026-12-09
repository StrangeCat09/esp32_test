#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include "Common.h"

namespace radar {

const int   MAX_PLANES = 30;
const int   REFRESH_SEC = 30;
const float RANGE_KM = 60;
const float SWEEP_SEC = 4.8f;
const int   TRAIL_DEG = 50;
const int   R = 118;

struct Airport { const char* name; double lat; double lon; };
const Airport AIRPORTS[] = {
  {"BUSAN",   35.1795, 128.9382},
  {"INCHEON", 37.4602, 126.4407},
  {"GIMPO",   37.5583, 126.7906},
  {"JEJU",    33.5113, 126.4930},
  {"HANEDA",  35.5494, 139.7798},
};
const int AIRPORTS_LEN = sizeof(AIRPORTS) / sizeof(AIRPORTS[0]);

struct AircraftPoint {
  float distanceKm, bearingDeg;
  int altitudeFt;
  float trackDeg;
  char flight[10];
};

int airportIdx = 0;
float sweepAngle = 0;
AircraftPoint planes[MAX_PLANES], pending[MAX_PLANES];
int planeCount = 0, pendingCount = 0;
bool apiOk = false, pendingOk = false;
char statusMsg[16] = "LOADING";
volatile bool pendingReady = false, fetchBusy = false;
volatile uint32_t gen = 0, fetchGen = 0, pendingGen = 0;
unsigned long lastFetch = 0;
SemaphoreHandle_t mtx = nullptr;
uint16_t gBright, gMid, gDim, gDark, cRed;

double d2r(double d) { return d * M_PI / 180.0; }

float distanceKm(double lat1, double lon1, double lat2, double lon2) {
  double dLat = d2r(lat2 - lat1), dLon = d2r(lon2 - lon1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(d2r(lat1)) * cos(d2r(lat2)) * sin(dLon / 2) * sin(dLon / 2);
  return 6371.0 * 2 * atan2(sqrt(a), sqrt(1 - a));
}

float bearingDeg(double lat1, double lon1, double lat2, double lon2) {
  double y = sin(d2r(lon2 - lon1)) * cos(d2r(lat2));
  double x = cos(d2r(lat1)) * sin(d2r(lat2)) - sin(d2r(lat1)) * cos(d2r(lat2)) * cos(d2r(lon2 - lon1));
  double b = atan2(y, x) * 180.0 / M_PI;
  return b < 0 ? b + 360.0 : b;
}

float angleBehind(float sweep, float b) {
  float d = sweep - b;
  while (d < 0) d += 360;
  while (d >= 360) d -= 360;
  return d;
}

bool fetchFromUrl(const String& url, const Airport& ap) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(12000);
  if (!http.begin(client, url)) { strcpy(statusMsg, "BEGIN ERR"); return false; }
  http.addHeader("User-Agent", "ESP32-C3-Radar360/1.0");
  http.addHeader("Accept-Encoding", "identity");
  int code = http.GET();
  if (code != 200) {
    snprintf(statusMsg, sizeof(statusMsg), "HTTP %d", code);
    http.end();
    return false;
  }
  JsonDocument filter;
  for (const char* key : {"ac", "aircraft"}) {
    JsonObject f = filter[key][0].to<JsonObject>();
    f["lat"] = true; f["lon"] = true; f["alt_baro"] = true; f["alt_geom"] = true;
    f["track"] = true; f["flight"] = true;
  }
  JsonDocument doc;
  DeserializationError err;
  if (http.getSize() > 0) {
    err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  } else {
    String payload = http.getString();
    err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  }
  http.end();
  if (err) { snprintf(statusMsg, sizeof(statusMsg), "JSON %s", err.c_str()); return false; }

  JsonArray arr = doc["ac"].as<JsonArray>();
  if (arr.isNull()) arr = doc["aircraft"].as<JsonArray>();
  static AircraftPoint temp[MAX_PLANES];
  int n = 0;
  for (JsonObject ac : arr) {
    if (n >= MAX_PLANES) break;
    if (!ac["lat"].is<float>() || !ac["lon"].is<float>()) continue;
    double lat = ac["lat"], lon = ac["lon"];
    float d = distanceKm(ap.lat, ap.lon, lat, lon);
    if (d > RANGE_KM) continue;
    AircraftPoint& p = temp[n++];
    p.distanceKm = d;
    p.bearingDeg = bearingDeg(ap.lat, ap.lon, lat, lon);
    if (ac["alt_baro"].is<int>())      p.altitudeFt = ac["alt_baro"];
    else if (ac["alt_geom"].is<int>()) p.altitudeFt = ac["alt_geom"];
    else if (ac["alt_baro"].is<const char*>()) p.altitudeFt = 0;
    else p.altitudeFt = -1;
    p.trackDeg = ac["track"].is<float>() ? (float)ac["track"] : -1.0f;
    strncpy(p.flight, ac["flight"] | "", sizeof(p.flight) - 1);
    p.flight[sizeof(p.flight) - 1] = '\0';
    for (int i = strlen(p.flight) - 1; i >= 0 && p.flight[i] == ' '; i--) p.flight[i] = '\0';
  }
  xSemaphoreTake(mtx, portMAX_DELAY);
  pendingCount = n;
  memcpy(pending, temp, sizeof(AircraftPoint) * n);
  pendingOk = true;
  pendingGen = fetchGen;
  pendingReady = true;
  xSemaphoreGive(mtx);
  Serial.printf("[RADAR] %d aircraft near %s\n", n, ap.name);
  return true;
}

void fetchTask(void*) {
  const Airport& ap = AIRPORTS[airportIdx];
  int nm = max(10, (int)roundf(RANGE_KM / 1.852f));
  String la = String(ap.lat, 4), lo = String(ap.lon, 4);
  bool ok = WiFi.status() == WL_CONNECTED &&
            (fetchFromUrl("https://api.adsb.lol/v2/point/" + la + "/" + lo + "/" + nm, ap) ||
             fetchFromUrl("https://opendata.adsb.fi/api/v2/lat/" + la + "/lon/" + lo + "/dist/" + nm, ap));
  if (!ok) {
    if (WiFi.status() != WL_CONNECTED) strcpy(statusMsg, "NO WIFI");
    xSemaphoreTake(mtx, portMAX_DELAY);
    pendingOk = false; pendingGen = fetchGen; pendingReady = true;
    xSemaphoreGive(mtx);
  }
  fetchBusy = false; netBusy = false;
  vTaskDelete(NULL);
}

void startFetch() {
  if (fetchBusy || netBusy) return;
  fetchBusy = true; netBusy = true;
  lastFetch = millis();
  fetchGen = gen;
  xTaskCreate(fetchTask, "radar", 16384, NULL, 1, NULL);
}

void applyPending() {
  if (!pendingReady) return;
  xSemaphoreTake(mtx, portMAX_DELAY);
  if (pendingGen == gen) {
    planeCount = pendingCount;
    memcpy(planes, pending, sizeof(AircraftPoint) * planeCount);
    apiOk = pendingOk;
  }
  pendingReady = false;
  xSemaphoreGive(mtx);
}

void drawAirplane(int cx, int cy, float heading, uint16_t color) {
  float rad = heading * DEG_TO_RAD, s = sinf(rad), c = cosf(rad);
  const float k = 0.55f;
  auto X = [&](float lx, float ly) { return cx + (int)roundf((lx * c - ly * s) * k); };
  auto Y = [&](float lx, float ly) { return cy + (int)roundf((lx * s + ly * c) * k); };
  canvas.fillTriangle(X(0, -11), Y(0, -11), X(-2, -4), Y(-2, -4), X(2, -4), Y(2, -4), color);
  canvas.fillTriangle(X(-2, -4), Y(-2, -4), X(2, -4), Y(2, -4), X(0, 10), Y(0, 10), color);
  canvas.fillTriangle(X(0, -4), Y(0, -4), X(-11, 3), Y(-11, 3), X(11, 3), Y(11, 3), color);
  canvas.fillTriangle(X(0, 5), Y(0, 5), X(-5, 10), Y(-5, 10), X(5, 10), Y(5, 10), color);
}

void drawFrame() {
  canvas.fillScreen(TFT_BLACK);
  for (int i = TRAIL_DEG; i >= 0; i -= 2) {
    uint8_t g = 20 + (uint8_t)((TRAIL_DEG - i) * 140 / TRAIL_DEG);
    float rad = (sweepAngle - i - 90) * DEG_TO_RAD;
    canvas.drawLine(CX, CY, CX + cosf(rad) * R, CY + sinf(rad) * R, canvas.color565(0, g, g / 4));
  }
  float srad = (sweepAngle - 90) * DEG_TO_RAD;
  canvas.drawLine(CX, CY, CX + cosf(srad) * R, CY + sinf(srad) * R, gBright);

  int step = R / 4;
  for (int i = 1; i <= 3; i++) canvas.drawCircle(CX, CY, step * i, gDim);
  canvas.drawCircle(CX, CY, R, gBright);
  canvas.drawCircle(CX, CY, R - 1, gBright);
  canvas.drawFastHLine(CX - R, CY, R * 2, gDark);
  canvas.drawFastVLine(CX, CY - R, R * 2, gDark);
  for (int a = 0; a < 360; a += 10) {
    float rad = (a - 90) * DEG_TO_RAD;
    int len = (a % 30 == 0) ? 7 : 3;
    canvas.drawLine(CX + cosf(rad) * (R - len), CY + sinf(rad) * (R - len),
                    CX + cosf(rad) * R, CY + sinf(rad) * R, gBright);
  }
  canvas.setFont(&fonts::Font0);
  canvas.setTextDatum(middle_left);
  canvas.setTextColor(gMid);
  for (int i = 1; i <= 3; i++) canvas.drawString(String((int)roundf(RANGE_KM * i / 4)), CX + 3, CY - step * i + 5);
  canvas.setTextDatum(middle_center);
  canvas.drawString("N", CX, CY - R + 13);

  for (int i = 0; i < planeCount; i++) {
    AircraftPoint& p = planes[i];
    float age = angleBehind(sweepAngle, p.bearingDeg);
    float fade = (age > 240) ? max(0.35f, 1.0f - (age - 240.0f) / 120.0f) : 1.0f;
    float rr = p.distanceKm / RANGE_KM * (R - 4);
    float rad = (p.bearingDeg - 90) * DEG_TO_RAD;
    int x = CX + cosf(rad) * rr, y = CY + sinf(rad) * rr;
    uint8_t r, g, b;
    if (p.altitudeFt >= 30000)      { r = 0;   g = 230; b = 255; }
    else if (p.altitudeFt >= 10000) { r = 60;  g = 255; b = 60;  }
    else if (p.altitudeFt >= 0)     { r = 255; g = 220; b = 0;   }
    else                            { r = 255; g = 70;  b = 70;  }
    uint16_t col = canvas.color565(r * fade, g * fade, b * fade);
    if (p.trackDeg >= 0) {
      float tr = (p.trackDeg - 90) * DEG_TO_RAD;
      canvas.drawLine(x, y, x + cosf(tr) * 12, y + sinf(tr) * 12, col);
    }
    drawAirplane(x, y, p.trackDeg >= 0 ? p.trackDeg : 0, col);
    if (age < 120) {
      canvas.setTextDatum(top_left);
      canvas.setTextColor(TFT_WHITE);
      canvas.drawString(p.flight[0] ? p.flight : "UNK", x + 7, y - 8);
      if (p.altitudeFt >= 0) {
        canvas.setTextColor(TFT_YELLOW);
        canvas.drawString(p.altitudeFt >= 1000 ? String("FL") + String(p.altitudeFt / 100) : String(p.altitudeFt), x + 7, y);
      }
    }
  }
  canvas.fillCircle(CX, CY, 2, gBright);

  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::Font2);
  if (apiOk) { canvas.setTextColor(gBright); canvas.drawString(String("AC ") + planeCount, CX, 30); }
  else       { canvas.setTextColor(cRed);    canvas.drawString(statusMsg, CX, 30); }
  canvas.setTextColor(gBright);
  canvas.drawString(AIRPORTS[airportIdx].name, CX, 192);
  struct tm ti;
  char tStr[12] = "--:--:--";
  if (getLocalTime(&ti, 0)) snprintf(tStr, sizeof(tStr), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString(String(tStr) + "  R" + String((int)RANGE_KM) + "km", CX, 210);
  canvas.pushSprite(0, 0);
}

void begin() {
  if (!mtx) mtx = xSemaphoreCreateMutex();
  gBright = lcd.color565(0, 255, 60);
  gMid    = lcd.color565(0, 200, 50);
  gDim    = lcd.color565(20, 110, 50);
  gDark   = lcd.color565(10, 55, 30);
  cRed    = lcd.color565(255, 80, 80);

  if (!apiOk || millis() - lastFetch > REFRESH_SEC * 1000UL) startFetch();
}

void loop() {
  static unsigned long lastFrame = 0;
  unsigned long now = millis();
  if (now - lastFrame >= 40) {
    float dt = min((now - lastFrame) / 1000.0f, 0.2f);
    lastFrame = now;
    applyPending();
    drawFrame();
    sweepAngle += 360.0f / SWEEP_SEC * dt;
    while (sweepAngle >= 360) sweepAngle -= 360;
  }
  if (!fetchBusy && millis() - lastFetch > REFRESH_SEC * 1000UL) startFetch();
}

void button() {
  airportIdx = (airportIdx + 1) % AIRPORTS_LEN;
  gen = gen + 1;
  planeCount = 0;
  apiOk = false;
  strcpy(statusMsg, "LOADING");
  lastFetch = 0;
}

void end() {}

}
