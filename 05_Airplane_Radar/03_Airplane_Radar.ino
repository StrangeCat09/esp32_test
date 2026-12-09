#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <LovyanGFX.hpp>
#include <time.h>
#include "WiFiSetup.h"
#include "WebPage.h"

const int PIN_SCLK = 4;
const int PIN_MOSI = 6;
const int PIN_DC   = 10;
const int PIN_CS   = 7;
const int PIN_RST  = 3;
const int PIN_BTN  = 9;

const int   MAX_PLANES = 30;
const int   FRAME_MS   = 40;
const float RANGES_KM[] = {30, 60, 100, 150};
const int   RANGES_LEN  = sizeof(RANGES_KM) / sizeof(RANGES_KM[0]);

struct Airport { const char* code; const char* name; double lat; double lon; };
const Airport AIRPORTS[] = {
  {"RKPK", "BUSAN",   35.1795, 128.9382},
  {"RKSI", "INCHEON", 37.4602, 126.4407},
  {"RKSS", "GIMPO",   37.5583, 126.7906},
  {"RKPC", "JEJU",    33.5113, 126.4930},
  {"RKTN", "DAEGU",   35.8941, 128.6589},
  {"RKJB", "MUAN",    34.9914, 126.3828},
  {"RJTT", "HANEDA",  35.5494, 139.7798},
  {"RJBB", "KANSAI",  34.4347, 135.2440},
};
const int AIRPORTS_LEN = sizeof(AIRPORTS) / sizeof(AIRPORTS[0]);

struct RadarSettings {
  uint16_t version;
  char  name[16];
  double lat, lon;
  int   presetIdx;
  float rangeKm;
  int   refreshSec;
  float sweepSec;
  int   trailDeg;
  int   labelMode;
  bool  showHeading;
  bool  showRings;
  int   altMinFt;
  int   altMaxFt;
  int   maxPlanes;
};
const uint16_t SETTINGS_VERSION = 3;
RadarSettings cfg;

void defaultSettings() {
  memset(&cfg, 0, sizeof(cfg));
  cfg.version = SETTINGS_VERSION;
  strcpy(cfg.name, AIRPORTS[0].name);
  cfg.lat = AIRPORTS[0].lat; cfg.lon = AIRPORTS[0].lon;
  cfg.presetIdx = 0;
  cfg.rangeKm = 60; cfg.refreshSec = 30;     cfg.sweepSec = 4.8f; cfg.trailDeg = 50;
  cfg.labelMode = 1; cfg.showHeading = true; cfg.showRings = true;
  cfg.altMinFt = -1; cfg.altMaxFt = 60000; cfg.maxPlanes = MAX_PLANES;
}

void loadSettings() {
  Preferences p;
  p.begin("radar", true);
  bool ok = p.getBytesLength("cfg") == sizeof(cfg) && p.getBytes("cfg", &cfg, sizeof(cfg)) == sizeof(cfg)
            && cfg.version == SETTINGS_VERSION;
  p.end();
  if (!ok) defaultSettings();
}

void saveSettings() {
  Preferences p;
  p.begin("radar", false);
  p.putBytes("cfg", &cfg, sizeof(cfg));
  p.end();
}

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
      cfg.pin_cs        = PIN_CS;
      cfg.pin_rst       = PIN_RST;
      cfg.pin_busy      = -1;
      cfg.panel_width   = 240;
      cfg.panel_height  = 240;
      cfg.readable      = false;
      cfg.invert        = true;
      cfg.rgb_order     = false;
      cfg.bus_shared    = false;
      _panel.config(cfg);
    }
    setPanel(&_panel);
  }
};

LGFX lcd;
LGFX_Sprite canvas(&lcd);
WebServer web(80);

const int CX = 120, CY = 120, R = 118;
uint16_t greenBright, green, greenDim, greenDark, colRed;

float sweepAngle = 0;

struct AircraftPoint {
  double lat, lon;
  float distanceKm, bearingDeg;
  int altitudeFt;
  float speedKt, trackDeg;
  char flight[10];
};

AircraftPoint planes[MAX_PLANES], pendingPlanes[MAX_PLANES];
int planeCount = 0, pendingPlaneCount = 0;
bool apiOk = false, pendingApiOk = false;
char statusMsg[16] = "WAIT...";
char lastServer[16] = "-";
volatile bool pendingReady = false;
volatile bool fetchBusy    = false;
volatile bool fetchRequestedAfterChange = false;
unsigned long lastFetch = 0, lastFetchOk = 0;
SemaphoreHandle_t dataMutex;
RadarSettings fetchCfg;
volatile uint32_t cfgGen = 0, fetchGen = 0, pendingGen = 0;

double d2r(double d) { return d * M_PI / 180.0; }

float distanceKm(double lat1, double lon1, double lat2, double lon2) {
  double dLat = d2r(lat2 - lat1), dLon = d2r(lon2 - lon1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(d2r(lat1)) * cos(d2r(lat2)) * sin(dLon / 2) * sin(dLon / 2);
  return 6371.0 * 2 * atan2(sqrt(a), sqrt(1 - a));
}

float bearingDeg(double lat1, double lon1, double lat2, double lon2) {
  double y = sin(d2r(lon2 - lon1)) * cos(d2r(lat2));
  double x = cos(d2r(lat1)) * sin(d2r(lat2)) -
             sin(d2r(lat1)) * cos(d2r(lat2)) * cos(d2r(lon2 - lon1));
  double b = atan2(y, x) * 180.0 / M_PI;
  return b < 0 ? b + 360.0 : b;
}

float angleBehindSweep(float sweep, float b) {
  float d = sweep - b;
  while (d < 0) d += 360;
  while (d >= 360) d -= 360;
  return d;
}

bool fetchFromUrl(const char* serverName, const String& url, const RadarSettings& c) {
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
    Serial.printf("[ADS-B] %s -> HTTP %d (%s), heap %u, RSSI %d\n", url.c_str(), code,
                  http.errorToString(code).c_str(), ESP.getFreeHeap(), WiFi.RSSI());
    http.end();
    return false;
  }

  JsonDocument filter;
  for (const char* key : {"ac", "aircraft"}) {
    JsonObject f = filter[key][0].to<JsonObject>();
    f["lat"] = true; f["lon"] = true; f["alt_baro"] = true; f["alt_geom"] = true;
    f["gs"] = true; f["track"] = true; f["flight"] = true;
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
  if (err) {
    snprintf(statusMsg, sizeof(statusMsg), "JSON %s", err.c_str());
    Serial.printf("[ADS-B] %s -> JSON error %s\n", url.c_str(), err.c_str());
    return false;
  }

  JsonArray arr = doc["ac"].as<JsonArray>();
  if (arr.isNull()) arr = doc["aircraft"].as<JsonArray>();

  static AircraftPoint temp[MAX_PLANES];
  int n = 0, limit = constrain(c.maxPlanes, 1, MAX_PLANES);
  for (JsonObject ac : arr) {
    if (!ac["lat"].is<float>() || !ac["lon"].is<float>()) continue;
    double lat = ac["lat"], lon = ac["lon"];
    float d = distanceKm(c.lat, c.lon, lat, lon);
    if (d > c.rangeKm) continue;

    int alt;
    if (ac["alt_baro"].is<int>())      alt = ac["alt_baro"];
    else if (ac["alt_geom"].is<int>()) alt = ac["alt_geom"];
    else if (ac["alt_baro"].is<const char*>()) alt = 0;
    else alt = -1;
    if (c.altMinFt >= 0 && alt < c.altMinFt) continue;
    if (alt > c.altMaxFt) continue;

    int slot = n;
    if (n >= limit) {
      int far = 0;
      for (int i = 1; i < n; i++) if (temp[i].distanceKm > temp[far].distanceKm) far = i;
      if (temp[far].distanceKm <= d) continue;
      slot = far;
    } else n++;

    AircraftPoint& p = temp[slot];
    p.lat = lat; p.lon = lon;
    p.distanceKm = d;
    p.bearingDeg = bearingDeg(c.lat, c.lon, lat, lon);
    p.altitudeFt = alt;
    p.speedKt  = ac["gs"] | 0.0f;
    p.trackDeg = ac["track"].is<float>() ? (float)ac["track"] : -1.0f;
    strncpy(p.flight, ac["flight"] | "", sizeof(p.flight) - 1);
    p.flight[sizeof(p.flight) - 1] = '\0';
    for (int i = strlen(p.flight) - 1; i >= 0 && p.flight[i] == ' '; i--) p.flight[i] = '\0';
  }

  xSemaphoreTake(dataMutex, portMAX_DELAY);
  pendingPlaneCount = n;
  memcpy(pendingPlanes, temp, sizeof(AircraftPoint) * n);
  pendingApiOk = true;
  pendingGen = fetchGen;
  pendingReady = true;
  strncpy(lastServer, serverName, sizeof(lastServer) - 1);
  xSemaphoreGive(dataMutex);
  Serial.printf("[ADS-B] %s: %d aircraft within %.0f km (free heap %u, RSSI %d)\n",
                serverName, n, c.rangeKm, ESP.getFreeHeap(), WiFi.RSSI());
  return true;
}

void fetchTask(void*) {
  const RadarSettings& c = fetchCfg;
  int nm = max(10, (int)roundf(c.rangeKm / 1.852f));
  String la = String(c.lat, 4), lo = String(c.lon, 4);

  if (WiFi.status() != WL_CONNECTED) {
    strcpy(statusMsg, "NO WIFI");
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    pendingApiOk = false; pendingGen = fetchGen; pendingReady = true;
    xSemaphoreGive(dataMutex);
  } else if (!fetchFromUrl("adsb.lol", "https://api.adsb.lol/v2/point/" + la + "/" + lo + "/" + nm, c) &&
             !fetchFromUrl("adsb.fi", "https://opendata.adsb.fi/api/v2/lat/" + la + "/lon/" + lo + "/dist/" + nm, c)) {
    xSemaphoreTake(dataMutex, portMAX_DELAY);
    pendingApiOk = false;
    pendingGen = fetchGen;
    pendingReady = true;
    xSemaphoreGive(dataMutex);
    Serial.printf("[ADS-B] all servers failed: %s\n", statusMsg);
  }
  fetchBusy = false;
  vTaskDelete(NULL);
}

void startFetch() {
  if (fetchBusy) return;
  fetchBusy = true;
  lastFetch = millis();
  fetchCfg = cfg;
  fetchGen = cfgGen;
  xTaskCreate(fetchTask, "fetch", 16384, NULL, 1, NULL);
}

void applyPending() {
  if (!pendingReady) return;
  xSemaphoreTake(dataMutex, portMAX_DELAY);
  if (pendingGen != cfgGen) {
    pendingReady = false;
    xSemaphoreGive(dataMutex);
    return;
  }
  planeCount = pendingPlaneCount;
  memcpy(planes, pendingPlanes, sizeof(AircraftPoint) * planeCount);
  apiOk = pendingApiOk;
  if (apiOk) lastFetchOk = millis();
  pendingReady = false;
  xSemaphoreGive(dataMutex);
}

void settingsChanged(bool needRefetch) {
  saveSettings();
  if (needRefetch) {
    cfgGen = cfgGen + 1;
    planeCount = 0;
    apiOk = false;
    strcpy(statusMsg, "LOADING");
    fetchRequestedAfterChange = true;
  }
}

void selectPreset(int idx) {
  idx = (idx % AIRPORTS_LEN + AIRPORTS_LEN) % AIRPORTS_LEN;
  cfg.presetIdx = idx;
  strncpy(cfg.name, AIRPORTS[idx].name, sizeof(cfg.name) - 1);
  cfg.lat = AIRPORTS[idx].lat;
  cfg.lon = AIRPORTS[idx].lon;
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
  float rangeKm = cfg.rangeKm;
  int trail = constrain(cfg.trailDeg, 0, 180);

  canvas.fillScreen(TFT_BLACK);

  for (int i = trail; i >= 0; i -= 2) {
    float a = sweepAngle - i;
    uint8_t g = 20 + (uint8_t)(trail ? (trail - i) * 140 / trail : 140);
    float rad = (a - 90) * DEG_TO_RAD;
    canvas.drawLine(CX, CY, CX + cosf(rad) * R, CY + sinf(rad) * R, canvas.color565(0, g, g / 4));
  }
  float srad = (sweepAngle - 90) * DEG_TO_RAD;
  canvas.drawLine(CX, CY, CX + cosf(srad) * R, CY + sinf(srad) * R, greenBright);

  int step = R / 4;
  for (int i = 1; i <= 3; i++) canvas.drawCircle(CX, CY, step * i, greenDim);
  canvas.drawCircle(CX, CY, R, greenBright);
  canvas.drawCircle(CX, CY, R - 1, greenBright);
  canvas.drawFastHLine(CX - R, CY, R * 2, greenDark);
  canvas.drawFastVLine(CX, CY - R, R * 2, greenDark);

  for (int a = 0; a < 360; a += 10) {
    float rad = (a - 90) * DEG_TO_RAD;
    int len = (a % 30 == 0) ? 7 : 3;
    canvas.drawLine(CX + cosf(rad) * (R - len), CY + sinf(rad) * (R - len),
                    CX + cosf(rad) * R, CY + sinf(rad) * R, greenBright);
  }

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(green);
  if (cfg.showRings) {
    canvas.setTextDatum(middle_left);
    for (int i = 1; i <= 3; i++)
      canvas.drawString(String((int)roundf(rangeKm * i / 4)), CX + 3, CY - step * i + 5);
  }
  canvas.setTextDatum(middle_center);
  canvas.drawString("N", CX, CY - R + 13);

  for (int i = 0; i < planeCount; i++) {
    AircraftPoint& p = planes[i];
    float age = angleBehindSweep(sweepAngle, p.bearingDeg);
    float fade = (age > 240) ? max(0.35f, 1.0f - (age - 240.0f) / 120.0f) : 1.0f;

    float rr = p.distanceKm / rangeKm * (R - 4);
    if (rr > R - 4) continue;
    float rad = (p.bearingDeg - 90) * DEG_TO_RAD;
    int x = CX + cosf(rad) * rr, y = CY + sinf(rad) * rr;

    uint8_t r, g, b;
    if (p.altitudeFt >= 30000)      { r = 0;   g = 230; b = 255; }
    else if (p.altitudeFt >= 10000) { r = 60;  g = 255; b = 60;  }
    else if (p.altitudeFt >= 0)     { r = 255; g = 220; b = 0;   }
    else                            { r = 255; g = 70;  b = 70;  }
    uint16_t col = canvas.color565(r * fade, g * fade, b * fade);

    if (cfg.showHeading && p.trackDeg >= 0) {
      float tr = (p.trackDeg - 90) * DEG_TO_RAD;
      canvas.drawLine(x, y, x + cosf(tr) * 12, y + sinf(tr) * 12, col);
    }
    drawAirplane(x, y, p.trackDeg >= 0 ? p.trackDeg : 0, col);

    if (cfg.labelMode == 2 || (cfg.labelMode == 1 && age < 120)) {
      canvas.setTextDatum(top_left);
      canvas.setTextColor(TFT_WHITE);
      canvas.drawString(p.flight[0] ? p.flight : "UNK", x + 7, y - 8);
      if (p.altitudeFt >= 0) {
        canvas.setTextColor(TFT_YELLOW);
        canvas.drawString(p.altitudeFt >= 1000 ? String("FL") + String(p.altitudeFt / 100) : String(p.altitudeFt), x + 7, y);
      }
    }
  }

  canvas.fillCircle(CX, CY, 2, greenBright);

  canvas.setTextDatum(middle_center);
  canvas.setFont(&fonts::Font2);
  if (apiOk) {
    canvas.setTextColor(greenBright);
    canvas.drawString(String("AC ") + planeCount, CX, 30);
  } else {
    canvas.setTextColor(colRed);
    canvas.drawString(statusMsg, CX, 30);
  }

  canvas.setTextColor(greenBright);
  canvas.drawString(cfg.name, CX, 192);
  struct tm ti;
  char tStr[12] = "--:--:--";
  if (getLocalTime(&ti, 0)) snprintf(tStr, sizeof(tStr), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString(String(tStr) + "  R" + String((int)rangeKm) + "km", CX, 210);

  canvas.pushSprite(0, 0);
}

void showMessage(const char* l1, const char* l2 = "") {
  lcd.fillScreen(TFT_BLACK);
  lcd.setFont(&fonts::Font2);
  lcd.setTextDatum(middle_center);
  lcd.setTextColor(greenBright);
  lcd.drawString(l1, CX, CY - 10);
  lcd.setTextColor(TFT_WHITE);
  lcd.drawString(l2, CX, CY + 10);
}

void handleButton() {
  int ev = wifiSetupButton();
  if (ev == BTN_SHORT || ev == BTN_LONG) {
    if (ev == BTN_LONG) {
      float next = RANGES_KM[0];
      for (int i = 0; i < RANGES_LEN; i++) if (RANGES_KM[i] > cfg.rangeKm + 0.5f) { next = RANGES_KM[i]; break; }
      cfg.rangeKm = next;
    } else {
      selectPreset(cfg.presetIdx < 0 ? 0 : cfg.presetIdx + 1);
    }
    Serial.printf("[BTN] %s, range %.0f km\n", cfg.name, cfg.rangeKm);
    settingsChanged(true);
  }
}

void sendJson(JsonDocument& d) {
  String out;
  serializeJson(d, out);
  web.send(200, "application/json", out);
}

void handleState() {
  JsonDocument d;
  JsonObject s = d["cfg"].to<JsonObject>();
  s["name"] = cfg.name; s["lat"] = cfg.lat; s["lon"] = cfg.lon; s["preset"] = cfg.presetIdx;
  s["range"] = cfg.rangeKm; s["refresh"] = cfg.refreshSec; s["sweep"] = cfg.sweepSec;
  s["trail"] = cfg.trailDeg; s["labels"] = cfg.labelMode; s["heading"] = cfg.showHeading;
  s["rings"] = cfg.showRings; s["altMin"] = cfg.altMinFt; s["altMax"] = cfg.altMaxFt;
  s["maxPlanes"] = cfg.maxPlanes;

  JsonArray pr = d["presets"].to<JsonArray>();
  for (int i = 0; i < AIRPORTS_LEN; i++) {
    JsonObject a = pr.add<JsonObject>();
    a["code"] = AIRPORTS[i].code; a["name"] = AIRPORTS[i].name;
  }

  JsonObject st = d["status"].to<JsonObject>();
  st["ok"] = apiOk; st["msg"] = statusMsg; st["server"] = lastServer;
  st["busy"] = (bool)fetchBusy;
  st["age"] = lastFetchOk ? (millis() - lastFetchOk) / 1000 : -1;
  st["ssid"] = WiFi.SSID(); st["ip"] = WiFi.localIP().toString(); st["rssi"] = WiFi.RSSI();
  st["heap"] = ESP.getFreeHeap(); st["uptime"] = millis() / 1000;

  JsonArray ac = d["planes"].to<JsonArray>();
  for (int i = 0; i < planeCount; i++) {
    JsonObject o = ac.add<JsonObject>();
    o["f"] = planes[i].flight; o["d"] = roundf(planes[i].distanceKm * 10) / 10;
    o["b"] = roundf(planes[i].bearingDeg); o["a"] = planes[i].altitudeFt;
    o["s"] = roundf(planes[i].speedKt); o["t"] = roundf(planes[i].trackDeg);
  }
  sendJson(d);
}

void handleSet() {
  bool refetch = false;
  if (web.hasArg("preset")) {
    selectPreset(web.arg("preset").toInt());
    refetch = true;
  }
  if (web.hasArg("lat") && web.hasArg("lon")) {
    double la = web.arg("lat").toDouble(), lo = web.arg("lon").toDouble();
    if (la >= -90 && la <= 90 && lo >= -180 && lo <= 180 && (la != cfg.lat || lo != cfg.lon)) {
      cfg.lat = la; cfg.lon = lo; cfg.presetIdx = -1; refetch = true;
    }
  }
  if (web.hasArg("name")) {
    String n = web.arg("name"); n.trim(); n.toUpperCase();
    if (n.length()) strncpy(cfg.name, n.c_str(), sizeof(cfg.name) - 1), cfg.name[sizeof(cfg.name) - 1] = 0;
  }
  if (web.hasArg("range"))   { float v = constrain(web.arg("range").toFloat(), 5.0f, 400.0f);
                               if (v != cfg.rangeKm) { cfg.rangeKm = v; refetch = true; } }
  if (web.hasArg("refresh")) cfg.refreshSec = constrain(web.arg("refresh").toInt(), 5, 300);
  if (web.hasArg("sweep"))   cfg.sweepSec   = constrain(web.arg("sweep").toFloat(), 1.0f, 30.0f);
  if (web.hasArg("trail"))   cfg.trailDeg   = constrain(web.arg("trail").toInt(), 0, 180);
  if (web.hasArg("labels"))  cfg.labelMode  = constrain(web.arg("labels").toInt(), 0, 2);
  if (web.hasArg("heading")) cfg.showHeading = web.arg("heading") == "1";
  if (web.hasArg("rings"))   cfg.showRings   = web.arg("rings") == "1";
  if (web.hasArg("altMin"))  { int v = constrain(web.arg("altMin").toInt(), -1, 60000);
                               if (v != cfg.altMinFt) { cfg.altMinFt = v; refetch = true; } }
  if (web.hasArg("altMax"))  { int v = constrain(web.arg("altMax").toInt(), 0, 60000);
                               if (v != cfg.altMaxFt) { cfg.altMaxFt = v; refetch = true; } }
  if (web.hasArg("maxPlanes")) { int v = constrain(web.arg("maxPlanes").toInt(), 1, MAX_PLANES);
                               if (v != cfg.maxPlanes) { cfg.maxPlanes = v; refetch = true; } }
  settingsChanged(refetch);
  Serial.printf("[WEB] settings: %s %.4f,%.4f R%.0f\n", cfg.name, cfg.lat, cfg.lon, cfg.rangeKm);
  handleState();
}

void handleAction() {
  String a = web.arg("a");
  if (a == "refresh") {
    fetchRequestedAfterChange = true;
  } else if (a == "defaults") {
    defaultSettings();
    settingsChanged(true);
  } else if (a == "wifireset") {
    web.send(200, "application/json", "{\"restart\":true}");
    delay(300);
    wifiSetupReset();
    ESP.restart();
  }
  handleState();
}

void startWeb() {
  web.on("/", []() { web.send_P(200, "text/html; charset=utf-8", RADAR_PAGE); });
  web.on("/api/state", handleState);
  web.on("/api/set", HTTP_POST, handleSet);
  web.on("/api/action", HTTP_POST, handleAction);
  web.onNotFound([]() { web.send(404, "text/plain", "Not found"); });
  web.begin();
  Serial.printf("[WEB] control panel: http://%s/\n", WiFi.localIP().toString().c_str());
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);
  dataMutex = xSemaphoreCreateMutex();
  loadSettings();

  lcd.init();
  greenBright = lcd.color565(0, 255, 60);
  green       = lcd.color565(0, 200, 50);
  greenDim    = lcd.color565(20, 110, 50);
  greenDark   = lcd.color565(10, 55, 30);
  colRed      = lcd.color565(255, 80, 80);

  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    canvas.setColorDepth(8);
    canvas.createSprite(240, 240);
  }

  wifiSetupBegin(lcd, PIN_BTN, 4000);
  startWeb();

  showMessage("RADAR 360", "Time sync...");
  configTzTime("KST-9", "pool.ntp.org", "time.google.com");
  unsigned long t0 = millis();
  while (time(nullptr) < 1700000000 && millis() - t0 < 10000) delay(200);

  Serial.printf("Free heap: %u\n", ESP.getFreeHeap());
  startFetch();
}

void loop() {
  handleButton();
  web.handleClient();

  static unsigned long lastFrame = 0;
  unsigned long now = millis();
  if (now - lastFrame >= FRAME_MS) {
    float dt = (now - lastFrame) / 1000.0f;
    if (dt > 0.2f) dt = 0.2f;
    lastFrame = now;
    applyPending();
    drawFrame();
    sweepAngle += 360.0f / cfg.sweepSec * dt;
    while (sweepAngle >= 360) sweepAngle -= 360;
  }

  if (!fetchBusy && (fetchRequestedAfterChange || millis() - lastFetch > cfg.refreshSec * 1000UL)) {
    fetchRequestedAfterChange = false;
    startFetch();
  }
}
