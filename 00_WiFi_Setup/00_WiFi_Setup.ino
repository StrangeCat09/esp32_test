#include <LovyanGFX.hpp>
#include <WebServer.h>
#include "WiFiSetup.h"

const int PIN_SCLK = 4;
const int PIN_MOSI = 6;
const int PIN_DC   = 10;
const int PIN_CS   = 7;
const int PIN_RST  = 3;
const int PIN_BTN  = 9;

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
WebServer web(80);

const char STATUS_PAGE[] PROGMEM = R"HTML(<!doctype html><html lang=ko><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1"><title>ESP32 상태</title>
<style>body{font-family:system-ui,sans-serif;max-width:420px;margin:auto;padding:16px;background:#111;color:#eee}
h2{margin:.2em 0 .6em}.c{background:#1c1c1c;border-radius:12px;padding:4px 14px}.r{display:flex;justify-content:space-between;
padding:12px 0;border-bottom:1px solid #2a2a2a}.r:last-child{border:0}.r span{color:#999}.r b{font-variant-numeric:tabular-nums}
#bar{height:8px;border-radius:4px;background:#333;margin-top:6px}#bar i{display:block;height:100%;border-radius:4px;background:#2d7}
button{width:100%;margin-top:18px;padding:14px;font-size:16px;border:1px solid #733;border-radius:8px;background:#2a1114;color:#fbb}
.dim{color:#777;font-size:13px}</style></head><body>
<h2>ESP32-C3 상태</h2><div class=c>
<div class=r><span>와이파이</span><b id=ssid>-</b></div>
<div class=r><span>IP 주소</span><b id=ip>-</b></div>
<div class=r><span>신호 세기</span><b id=rssi>-</b></div><div id=bar><i id=bi></i></div>
<div class=r><span>MAC 주소</span><b id=mac>-</b></div>
<div class=r><span>켜진 시간</span><b id=up>-</b></div>
<div class=r><span>남은 메모리</span><b id=heap>-</b></div>
<div class=r><span>칩</span><b id=chip>-</b></div></div>
<button onclick="if(confirm('저장된 와이파이를 지우고 재시작할까요?'))fetch('/reset',{method:'POST'}).then(()=>document.body.innerHTML='<h2>재시작 중...</h2><p>보드 화면의 설정 AP에 다시 접속하세요.</p>')">와이파이 초기화</button>
<p class=dim>2초마다 자동 갱신</p>
<script>async function u(){try{const s=await(await fetch('/api')).json();for(const k of['ssid','ip','mac','chip'])document.getElementById(k).textContent=s[k];
document.getElementById('rssi').textContent=s.rssi+' dBm';document.getElementById('bi').style.width=Math.max(5,Math.min(100,(s.rssi+95)*2))+'%';
const t=s.up;document.getElementById('up').textContent=Math.floor(t/3600)+'시간 '+Math.floor(t%3600/60)+'분 '+t%60+'초';
document.getElementById('heap').textContent=Math.round(s.heap/1024)+' KB'}catch(e){}setTimeout(u,2000)}u()</script></body></html>)HTML";

void startWeb() {
  web.on("/", []() { web.send_P(200, "text/html; charset=utf-8", STATUS_PAGE); });
  web.on("/api", []() {
    String j = "{\"ssid\":\"" + WiFi.SSID() + "\",\"ip\":\"" + WiFi.localIP().toString() +
               "\",\"rssi\":" + WiFi.RSSI() + ",\"mac\":\"" + WiFi.macAddress() +
               "\",\"up\":" + (millis() / 1000) + ",\"heap\":" + ESP.getFreeHeap() +
               ",\"chip\":\"" + ESP.getChipModel() + " rev" + ESP.getChipRevision() + "\"}";
    web.send(200, "application/json", j);
  });
  web.on("/reset", HTTP_POST, []() {
    web.send(200, "text/plain", "ok");
    delay(300);
    wifiSetupReset();
    ESP.restart();
  });
  web.begin();
  Serial.printf("상태 페이지: http://%s/\n", WiFi.localIP().toString().c_str());
}

void setup() {
  Serial.begin(115200);
  lcd.init();
  wifiSetupBegin(lcd, PIN_BTN, 0);
  startWeb();
}

void loop() {
  web.handleClient();

  static unsigned long lastDraw = 0;
  static bool wasConnected = true;
  bool connected = WiFi.status() == WL_CONNECTED;
  static int lastRssi = 0;
  int rssi = WiFi.RSSI();

  if ((millis() - lastDraw > 2000 && abs(rssi - lastRssi) >= 3) || connected != wasConnected) {
    lastDraw = millis();
    lastRssi = rssi;
    if (connected) wifiSetupShowStatus();
    else {
      lcd.fillScreen(TFT_BLACK);
      lcd.setFont(&fonts::Font2);
      lcd.setTextDatum(middle_center);
      lcd.setTextColor(TFT_ORANGE);
      lcd.drawString("WiFi lost, reconnecting...", 120, 120);
    }
    wasConnected = connected;
  }

  int ev = wifiSetupButton(3000);
  if (ev == BTN_IP) lastRssi = -999;
  if (ev == BTN_LONG) {
    wifiSetupReset();
    lcd.fillScreen(TFT_BLACK);
    lcd.setTextColor(TFT_YELLOW);
    lcd.drawString("WiFi reset -> restart", 120, 120);
    delay(1500);
    ESP.restart();
  }
  delay(20);
}
