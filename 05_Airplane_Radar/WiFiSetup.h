#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <LovyanGFX.hpp>

namespace wifisetup {

const uint32_t CONNECT_TIMEOUT_MS = 20000;
const uint32_t RESET_HOLD_MS      = 3000;
const uint32_t RESET_WINDOW_MS    = 5000;

lgfx::LGFX_Device* lcd = nullptr;
int  btnPin = 9;
char apName[24];
String savedSsid, savedPass;

void loadCreds() {
  Preferences p;
  p.begin("wifi", true);
  savedSsid = p.getString("ssid", "");
  savedPass = p.getString("pass", "");
  p.end();
}

void saveCreds(const String& s, const String& pw) {
  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", s);
  p.putString("pass", pw);
  p.end();
}

void clearCreds() {
  Preferences p;
  p.begin("wifi", false);
  p.clear();
  p.end();
}

const int CX = 120, CY = 120;

void drawFit(const String& text, int y, uint16_t color, int maxW, bool big) {
  const lgfx::IFont* fontsTry[] = { &fonts::Font4, &fonts::Font2, &fonts::Font0 };
  int start = big ? 0 : 1;
  lcd->setTextDatum(middle_center);
  lcd->setTextColor(color, TFT_BLACK);
  for (int i = start; i < 3; i++) {
    lcd->setFont(fontsTry[i]);
    if (lcd->textWidth(text) <= maxW || i == 2) {
      String t = text;
      while (t.length() > 1 && lcd->textWidth(t + "...") > maxW && lcd->textWidth(t) > maxW)
        t.remove(t.length() - 1);
      if (t != text) t += "...";
      lcd->drawString(t, CX, y);
      return;
    }
  }
}

void screenConnecting(const String& ssid, uint32_t elapsed, bool showResetHint) {
  static int lastDots = -1;
  int dots = (elapsed / 400) % 4;
  if (elapsed == 0) { lcd->fillScreen(TFT_BLACK); lastDots = -1; }
  if (dots == lastDots && elapsed != 0) return;
  lastDots = dots;
  lcd->startWrite();
  lcd->fillRect(20, 60, 200, 130, TFT_BLACK);
  drawFit("WiFi connecting" + String("....").substring(0, dots) + String("    ").substring(0, 4 - dots),
          80, TFT_WHITE, 200, false);
  drawFit(ssid, 115, TFT_CYAN, 190, true);

  int w = 140 * min(elapsed, CONNECT_TIMEOUT_MS) / CONNECT_TIMEOUT_MS;
  lcd->drawRoundRect(50, 145, 140, 8, 4, TFT_DARKGREY);
  lcd->fillRoundRect(50, 145, max(w, 8), 8, 4, TFT_CYAN);
  if (showResetHint) drawFit("Hold BOOT 3s: WiFi reset", 178, TFT_DARKGREY, 180, false);
  lcd->endWrite();
}

void screenMessage(const char* l1, const String& l2, uint16_t c1) {
  lcd->fillScreen(TFT_BLACK);
  drawFit(l1, 105, c1, 200, false);
  drawFit(l2, 135, TFT_WHITE, 190, false);
}

void screenPortal() {
  lcd->startWrite();
  lcd->fillScreen(TFT_BLACK);
  drawFit("WiFi Setup", 30, TFT_YELLOW, 160, false);
  drawFit(apName, 52, TFT_WHITE, 180, false);

  String qr = String("WIFI:T:nopass;S:") + apName + ";;";
  lcd->fillRoundRect(64, 68, 112, 112, 6, TFT_WHITE);
  lcd->qrcode(qr, 70, 74, 100, 3);
  drawFit("Join WiFi, then open", 196, TFT_LIGHTGREY, 170, false);
  drawFit("192.168.4.1", 214, TFT_CYAN, 140, false);
  lcd->endWrite();
}

void screenConnected() {
  lcd->startWrite();
  lcd->fillScreen(TFT_BLACK);

  uint16_t g = lcd->color565(0, 220, 100);
  lcd->fillCircle(CX, 58, 24, g);
  lcd->drawWideLine(CX - 11, 58, CX - 3, 67, 4, TFT_BLACK);
  lcd->drawWideLine(CX - 3, 67, CX + 12, 49, 4, TFT_BLACK);
  drawFit("WiFi Connected", 100, g, 200, false);
  drawFit(WiFi.SSID(), 132, TFT_WHITE, 200, true);
  drawFit(WiFi.localIP().toString(), 168, TFT_CYAN, 200, true);
  drawFit(String("Signal ") + WiFi.RSSI() + " dBm", 200, TFT_DARKGREY, 150, false);
  lcd->endWrite();
}

void radioTweak() {
  WiFi.setSleep(false);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
}

int tryConnect(const String& ssid, const String& pass, bool checkReset, void (*service)() = nullptr) {
  if (pass.length()) WiFi.begin(ssid.c_str(), pass.c_str());
  else               WiFi.begin(ssid.c_str());
  radioTweak();
  uint32_t t0 = millis(), pressedAt = 0;
  screenConnecting(ssid, 0, checkReset);
  while (millis() - t0 < CONNECT_TIMEOUT_MS ||
         (checkReset && pressedAt)) {
    if (WiFi.status() == WL_CONNECTED && !pressedAt) return 1;
    if (checkReset) {
      bool down = digitalRead(btnPin) == LOW;
      if (down && !pressedAt) pressedAt = millis();
      if (!down) pressedAt = 0;
      if (pressedAt && millis() - pressedAt >= RESET_HOLD_MS) return -1;
    }
    if (service) service();
    screenConnecting(ssid, millis() - t0, checkReset);
    delay(20);
  }
  return WiFi.status() == WL_CONNECTED ? 1 : 0;
}

WebServer* server = nullptr;
DNSServer* dns = nullptr;
String scanHtml, pageMsg;
String pendingSsid, pendingPass;
bool pending = false;

String esc(const String& s) {
  String o;
  for (char c : s) {
    switch (c) {
      case '&': o += "&amp;"; break;  case '<': o += "&lt;"; break;
      case '>': o += "&gt;"; break;   case '"': o += "&quot;"; break;
      case '\'': o += "&#39;"; break; default: o += c;
    }
  }
  return o;
}

void scan() {
  Serial.println("[WiFiSetup] scanning...");
  int n = WiFi.scanNetworks();

  int idx[40]; int m = 0;
  for (int i = 0; i < n && m < 40; i++) if (WiFi.SSID(i).length()) idx[m++] = i;
  for (int i = 0; i < m; i++)
    for (int j = i + 1; j < m; j++)
      if (WiFi.RSSI(idx[j]) > WiFi.RSSI(idx[i])) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
  scanHtml = "";
  int shown = 0;
  for (int i = 0; i < m && shown < 15; i++) {
    String s = WiFi.SSID(idx[i]);
    bool dup = false;
    for (int k = 0; k < i; k++) if (WiFi.SSID(idx[k]) == s) { dup = true; break; }
    if (dup) continue;
    int r = WiFi.RSSI(idx[i]);
    int bars = r > -55 ? 4 : r > -67 ? 3 : r > -78 ? 2 : 1;
    bool lock = WiFi.encryptionType(idx[i]) != WIFI_AUTH_OPEN;
    scanHtml += "<div class=it data-s=\"" + esc(s) + "\" onclick=pick(this)><b>" + esc(s) +
                "</b><span>" + String("▂▄▆█").substring(0, bars * 3) + (lock ? " 🔒" : "") + "</span></div>";
    shown++;
  }
  if (!shown) scanHtml = "<p class=dim>주변 와이파이를 찾지 못했어요</p>";
  WiFi.scanDelete();
}

const char PAGE_HEAD[] PROGMEM = R"(<!doctype html><html lang=ko><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>ESP32 WiFi 설정</title>
<style>body{font-family:system-ui,sans-serif;max-width:420px;margin:auto;padding:16px;background:#111;color:#eee}
h2{margin:.2em 0}.dim{color:#888;font-size:14px}.msg{background:#422;color:#fbb;padding:10px;border-radius:8px}
.ok{background:#143;color:#bfd}.it{display:flex;justify-content:space-between;padding:12px;margin:6px 0;
background:#222;border-radius:8px;cursor:pointer}.it:hover{background:#2a3a4a}.it span{color:#8cf}
label{display:block;margin-top:14px;font-size:14px;color:#aaa}input{width:100%;box-sizing:border-box;
padding:12px;font-size:16px;border-radius:8px;border:1px solid #444;background:#1b1b1b;color:#fff}
button{width:100%;margin-top:18px;padding:14px;font-size:17px;border:0;border-radius:8px;background:#08f;color:#fff}
a{color:#8cf}</style></head><body>)";

void handleRoot() {
  String h = FPSTR(PAGE_HEAD);
  h += "<h2>ESP32 WiFi 설정</h2><p class=dim>보드: " + String(apName) + "</p>";
  if (pageMsg.length()) h += "<p class=msg>" + pageMsg + "</p>";
  h += "<label>주변 와이파이 (누르면 아래에 입력돼요) · <a href=/scan>다시 찾기</a></label>" + scanHtml;
  h += "<form method=post action=/save>"
       "<label>와이파이 이름 (숨겨진 와이파이는 직접 입력, 대소문자 정확히)</label>"
       "<input name=s id=s required maxlength=32 autocapitalize=off autocomplete=off>"
       "<label>비밀번호 (없으면 비워두기)</label>"
       "<input name=p id=p type=password maxlength=63>"
       "<label><input type=checkbox style=width:auto onclick=\"p.type=this.checked?'text':'password'\"> 비밀번호 보기</label>"
       "<button>저장하고 연결</button></form>"
       "<p class=dim>2.4GHz 와이파이만 연결돼요.</p>"
       "<script>function pick(e){s.value=e.dataset.s;p.focus()}</script></body></html>";
  server->send(200, "text/html; charset=utf-8", h);
}

void handleScan() {
  scan();
  server->sendHeader("Location", "/", true);
  server->send(302, "text/plain", "");
}

void handleSave() {
  pendingSsid = server->arg("s");
  pendingPass = server->arg("p");
  pendingSsid.trim();
  if (!pendingSsid.length()) { server->sendHeader("Location", "/", true); server->send(302, "text/plain", ""); return; }
  String h = FPSTR(PAGE_HEAD);
  h += "<h2>연결하는 중...</h2><p class=ok>'" + esc(pendingSsid) + "'에 연결을 시도하고 있어요.<br>"
       "보드 화면을 확인하세요.</p><p class=dim>성공하면 보드 AP가 꺼지면서 이 페이지 연결이 끊겨요 (정상).<br>"
       "실패하면 약 25초 뒤 설정 페이지로 돌아와요.</p>"
       "<meta http-equiv=refresh content=\"25;url=/\"></body></html>";
  server->send(200, "text/html; charset=utf-8", h);
  pending = true;
}

void handleRedirect() {
  server->sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server->send(302, "text/plain", "");
}

void servicePortal() {
  dns->processNextRequest();
  server->handleClient();
}

void runPortal() {
  Serial.printf("[WiFiSetup] portal start: AP '%s'\n", apName);
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apName);
  radioTweak();
  delay(200);
  scan();

  dns = new DNSServer();
  dns->start(53, "*", WiFi.softAPIP());
  server = new WebServer(80);
  server->on("/", handleRoot);
  server->on("/scan", handleScan);
  server->on("/save", HTTP_POST, handleSave);
  server->onNotFound(handleRedirect);
  server->begin();
  screenPortal();

  while (true) {
    servicePortal();
    if (pending) {
      pending = false;
      uint32_t t = millis();
      while (millis() - t < 500) { servicePortal(); delay(5); }
      Serial.printf("[WiFiSetup] try '%s'\n", pendingSsid.c_str());
      int r = tryConnect(pendingSsid, pendingPass, false, servicePortal);
      if (r == 1) {
        saveCreds(pendingSsid, pendingPass);
        break;
      }
      wl_status_t st = WiFi.status();
      const char* why = (st == WL_NO_SSID_AVAIL) ? "Network not found" : "Connect failed";
      pageMsg = "'" + esc(pendingSsid) + "' 연결 실패: " +
                String(st == WL_NO_SSID_AVAIL ? "와이파이를 찾을 수 없어요 (이름 확인, 2.4GHz인지 확인)"
                                              : "비밀번호를 확인하세요");
      Serial.printf("[WiFiSetup] failed (%d)\n", st);
      WiFi.disconnect(false);
      screenMessage(why, pendingSsid, TFT_RED);
      t = millis();
      while (millis() - t < 2500) { servicePortal(); delay(5); }
      screenPortal();
    }
    delay(2);
  }

  server->stop(); delete server; server = nullptr;
  dns->stop();    delete dns;    dns = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  radioTweak();
  pageMsg = ""; scanHtml = "";
}

}

inline void wifiSetupBegin(lgfx::LGFX_Device& display, int bootPin = 9, uint32_t showMs = 2500) {
  using namespace wifisetup;
  lcd = &display;
  btnPin = bootPin;
  pinMode(btnPin, INPUT_PULLUP);
  uint8_t mac[6];
  WiFi.mode(WIFI_STA);
  WiFi.macAddress(mac);
  snprintf(apName, sizeof(apName), "ESP32-Setup-%02X%02X", mac[4], mac[5]);
  WiFi.persistent(false);

  loadCreds();
  bool reset = false;
  if (savedSsid.length()) {
    Serial.printf("[WiFiSetup] saved '%s'\n", savedSsid.c_str());

    uint32_t t0 = millis();
    int r = tryConnect(savedSsid, savedPass, true);
    while (r == 1 && millis() - t0 < RESET_WINDOW_MS) {
      if (digitalRead(btnPin) == LOW) {
        uint32_t p = millis();
        while (digitalRead(btnPin) == LOW) {
          if (millis() - p >= RESET_HOLD_MS) { r = -1; break; }
          delay(20);
        }
      }
      delay(20);
    }
    if (r == -1) {
      reset = true;
      clearCreds();
      Serial.println("[WiFiSetup] reset by BOOT button");
      screenMessage("WiFi reset", "Settings cleared", TFT_YELLOW);
      while (digitalRead(btnPin) == LOW) delay(20);
      delay(1000);
    } else if (r == 0) {
      Serial.println("[WiFiSetup] saved WiFi failed -> portal");
      wifisetup::pageMsg = "저장된 '" + esc(savedSsid) + "'에 연결하지 못했어요. 다시 설정해 주세요.";
      screenMessage("Connect failed", savedSsid, TFT_RED);
      delay(2000);
    }
    if (r != 1) runPortal();
  } else {
    runPortal();
  }
  (void)reset;
  Serial.printf("[WiFiSetup] connected '%s'  IP %s  RSSI %d\n",
                WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
  screenConnected();
  if (showMs) delay(showMs);
}

inline void wifiSetupReset() { wifisetup::clearCreds(); }

inline void wifiSetupShowStatus() { wifisetup::screenConnected(); }

inline void wifiSetupShowIp(uint32_t ms = 3000) {
  if (WiFi.status() == WL_CONNECTED) {
    wifisetup::screenConnected();
    Serial.printf("[WiFiSetup] IP %s\n", WiFi.localIP().toString().c_str());
  } else {
    wifisetup::screenMessage("No WiFi", "IP -", TFT_ORANGE);
    Serial.println("[WiFiSetup] not connected");
  }
  uint32_t t = millis();
  while (millis() - t < ms) delay(10);
}

enum { BTN_NONE = 0, BTN_SHORT, BTN_LONG, BTN_IP };

inline int wifiSetupButton(uint32_t longMs = 1000) {
  const uint32_t DOUBLE_MS = 350;
  static bool down = false, longDone = false;
  static uint32_t downAt = 0, upAt = 0;
  static uint8_t clicks = 0;
  bool pressed = digitalRead(wifisetup::btnPin) == LOW;
  uint32_t now = millis();
  if (pressed && !down) { down = true; longDone = false; downAt = now; }
  if (pressed && down && !longDone && now - downAt >= longMs) {
    longDone = true;
    clicks = 0;
    return BTN_LONG;
  }
  if (!pressed && down) {
    down = false;
    if (!longDone && now - downAt >= 30) {
      clicks++;
      upAt = now;
      if (clicks >= 2) {
        clicks = 0;
        wifiSetupShowIp();
        return BTN_IP;
      }
    }
  }
  if (!pressed && !down && clicks == 1 && now - upAt > DOUBLE_MS) {
    clicks = 0;
    return BTN_SHORT;
  }
  return BTN_NONE;
}
