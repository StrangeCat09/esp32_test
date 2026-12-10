#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include "WiFiSetup.h"
#include "Common.h"

// ===== 바꿔 보기 (숫자만 바꿔서 조절하는 곳) =====
const uint32_t FRAME_MS        = 33;      // 화면 갱신 간격 (ms)
const uint32_t HUNGER_DROP_MS  = 10000;   // 배고픔 감소 간격 (10000 = 10초)
const int      HUNGER_DROP_AMT = 5;       // 한 번에 줄어드는 배고픔 양
const int      FEED_AMOUNT     = 25;      // 밥 1번에 차오르는 배고픔 양
const int      FEEDS_PER_LEVEL = 5;       // 레벨업에 필요한 밥 횟수
const uint32_t SLEEP_AFTER_MS  = 60000;   // 반응 없을 때 자동 졸기 시간 (60초)
// =================================================

WebServer webServer(80);

String petName = "MOCHI";
int hunger = 80;
int level = 1;
int feedProgress = 0;
int love = 0;
bool forceSleep = false;
bool qrMode = false;

unsigned long lastFrame = 0;
unsigned long lastHungerAt = 0;
unsigned long lastActAt = 0;
unsigned long eatUntil = 0;
unsigned long playUntil = 0;
unsigned long petUntil = 0;
unsigned long nextBlinkAt = 0;
unsigned long blinkEndAt = 0;
unsigned long lastLedToggle = 0;
bool ledState = false;

// 휴대폰에 띄워 줄 웹 페이지 (HTML/CSS/JS)
const char HTML_PAGE[] PROGMEM = R"rawliteral(<!doctype html>
<html lang="ko">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>WEB DESK PET</title>
<style>
  *{box-sizing:border-box}
  body{margin:0;padding:18px;font-family:system-ui,-apple-system,sans-serif;background:#12141c;color:#f1f5f9;display:flex;justify-content:center}
  .card{width:100%;max-width:400px;background:#1d2130;border-radius:20px;padding:20px;box-shadow:0 10px 30px rgba(0,0,0,.4)}
  .top{display:flex;justify-content:space-between;align-items:center;margin-bottom:14px}
  h1{margin:0;font-size:24px;letter-spacing:1px}
  .badge{padding:6px 12px;border-radius:999px;font-size:13px;font-weight:700;background:#2a3147;color:#6ee7b7}
  .badge.warn{background:#4c1d24;color:#fda4af}
  .stats{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin:14px 0}
  .box{background:#141824;border-radius:14px;padding:12px;text-align:center}
  .lbl{font-size:12px;color:#94a3b8}
  .val{font-size:22px;font-weight:800;margin-top:4px}
  .bar-wrap{background:#141824;border-radius:14px;padding:12px;margin-bottom:16px}
  .bar-head{display:flex;justify-content:space-between;font-size:13px;margin-bottom:8px;color:#cbd5e1}
  .bar-bg{height:14px;background:#2a3147;border-radius:999px;overflow:hidden}
  .bar-fg{height:100%;width:80%;background:#34d399;border-radius:999px;transition:width .3s,background .3s}
  .btns{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-bottom:16px}
  button{border:0;border-radius:14px;padding:14px 10px;font-size:16px;font-weight:700;color:#fff;cursor:pointer}
  button:active{transform:scale(.96)}
  .b-feed{background:#10b981}
  .b-play{background:#3b82f6}
  .b-sleep{background:#8b5cf6;grid-column:span 2}
  .name-row{display:flex;gap:8px;margin-top:8px}
  input{flex:1;padding:11px 12px;border-radius:12px;border:1px solid #334155;background:#141824;color:#fff;font-size:15px}
  .b-save{background:#475569;padding:11px 16px;font-size:14px}
  .msg{margin-top:12px;text-align:center;font-size:13px;color:#94a3b8;min-height:18px}
</style>
</head>
<body>
<div class="card">
  <div class="top">
    <h1 id="name">MOCHI</h1>
    <span id="state" class="badge">HAPPY</span>
  </div>
  <div class="bar-wrap">
    <div class="bar-head"><span>배고픔 (FOOD)</span><b id="hungerTxt">80%</b></div>
    <div class="bar-bg"><div id="hungerBar" class="bar-fg"></div></div>
  </div>
  <div class="stats">
    <div class="box"><div class="lbl">레벨 (LEVEL)</div><div class="val" id="lv">LV.1</div><div class="lbl" id="prog">다음 레벨 0/5</div></div>
    <div class="box"><div class="lbl">친밀도 (LOVE)</div><div class="val" id="love">0</div><div class="lbl">보드 버튼 쓰다듬기</div></div>
  </div>
  <div class="btns">
    <button class="b-feed" onclick="act('feed')">밥 주기</button>
    <button class="b-play" onclick="act('play')">놀아주기</button>
    <button class="b-sleep" id="sleepBtn" onclick="act('sleep')">재우기 / 깨우기</button>
  </div>
  <div class="lbl">펫 이름 바꾸기 (영어/숫자 10자 이내)</div>
  <div class="name-row">
    <input id="nameIn" maxlength="10" placeholder="예: MOCHI">
    <button class="b-save" onclick="saveName()">저장</button>
  </div>
  <div class="msg" id="msg">보드와 연결됨</div>
</div>
<script>
const stateMap={HAPPY:"기분 좋음",YUM:"밥 먹는 중!",PLAY:"신나게 노는 중!",LOVE:"쓰다듬기 좋아!",SLEEP:"자는 중 Zzz",HUNGRY:"배고파요!",SOSO:"조금 출출함"};
function apply(d){
  document.getElementById('name').textContent=d.name;
  const st=document.getElementById('state');
  st.textContent=stateMap[d.state]||d.state;
  st.className='badge'+(d.state==='HUNGRY'?' warn':'');
  document.getElementById('hungerTxt').textContent=d.hunger+'%';
  const bar=document.getElementById('hungerBar');
  bar.style.width=d.hunger+'%';
  bar.style.background=d.hunger<=20?'#f43f5e':(d.hunger<=50?'#f59e0b':'#34d399');
  document.getElementById('lv').textContent='LV.'+d.lv;
  document.getElementById('prog').textContent='다음 레벨 '+d.prog+'/'+d.maxProg;
  document.getElementById('love').textContent=d.love;
  document.getElementById('sleepBtn').textContent=(d.state==='SLEEP')?'깨우기':'재우기';
}
async function refresh(){
  try{ const r=await fetch('/api/status'); apply(await r.json()); }
  catch(e){ document.getElementById('msg').textContent='연결 확인 중...'; }
}
async function act(c){
  try{
    const r=await fetch('/api/action?cmd='+c); apply(await r.json());
    const t={feed:'밥을 주었어요!',play:'같이 놀아주었어요!',sleep:'잠자기 상태를 바꿨어요!'};
    document.getElementById('msg').textContent=t[c]||'완료!';
  }catch(e){ document.getElementById('msg').textContent='전송 실패'; }
}
async function saveName(){
  const v=document.getElementById('nameIn').value.trim();
  if(!v)return;
  try{
    const r=await fetch('/api/name?v='+encodeURIComponent(v)); apply(await r.json());
    document.getElementById('nameIn').value='';
    document.getElementById('msg').textContent='이름을 바꿨어요!';
  }catch(e){ document.getElementById('msg').textContent='이름 변경 실패'; }
}
refresh();
setInterval(refresh,1000);
</script>
</body>
</html>)rawliteral";

// ----- 데이터 저장/불러오기 -----
void loadStats() {
  Preferences p;
  p.begin("webpet", true);
  level = p.getInt("level", 1);
  feedProgress = p.getInt("prog", 0);
  love = p.getInt("love", 0);
  petName = p.getString("name", "MOCHI");
  p.end();
  if (level < 1) level = 1;
  if (feedProgress < 0 || feedProgress >= FEEDS_PER_LEVEL) feedProgress = 0;
  if (love < 0) love = 0;
  if (petName.length() == 0) petName = "MOCHI";
}

void saveStats() {
  Preferences p;
  p.begin("webpet", false);
  p.putInt("level", level);
  p.putInt("prog", feedProgress);
  p.putInt("love", love);
  p.putString("name", petName);
  p.end();
}

// ----- 웹 서버 처리 -----
const char* currentStateCode(unsigned long now) {
  if (now < eatUntil)  return "YUM";
  if (now < playUntil) return "PLAY";
  if (now < petUntil)  return "LOVE";
  if (hunger <= 20)    return "HUNGRY";
  if (forceSleep || (now - lastActAt >= SLEEP_AFTER_MS)) return "SLEEP";
  if (hunger <= 50)    return "SOSO";
  return "HAPPY";
}

String buildStatusJson() {
  unsigned long now = millis();
  String s = "{\"name\":\""; s += petName;
  s += "\",\"lv\":";         s += level;
  s += ",\"prog\":";         s += feedProgress;
  s += ",\"maxProg\":";      s += FEEDS_PER_LEVEL;
  s += ",\"hunger\":";       s += hunger;
  s += ",\"love\":";         s += love;
  s += ",\"state\":\"";      s += currentStateCode(now);
  s += "\"}";
  return s;
}

void handleRoot() {
  qrMode = false;
  webServer.send(200, "text/html; charset=utf-8", HTML_PAGE);
}

void handleStatus() {
  webServer.send(200, "application/json", buildStatusJson());
}

void handleAction() {
  String cmd = webServer.arg("cmd");
  unsigned long now = millis();
  qrMode = false;

  if (cmd == "feed") {
    forceSleep = false;
    lastActAt = now;
    eatUntil = now + 2200UL;
    hunger = min(100, hunger + FEED_AMOUNT);
    feedProgress++;
    if (feedProgress >= FEEDS_PER_LEVEL) { feedProgress = 0; level++; }
    saveStats();
  } else if (cmd == "play") {
    forceSleep = false;
    lastActAt = now;
    playUntil = now + 2500UL;
    love++;
    hunger = max(0, hunger - 5);
    saveStats();
  } else if (cmd == "sleep") {
    bool sleeping = forceSleep || (now - lastActAt >= SLEEP_AFTER_MS);
    if (sleeping) { forceSleep = false; lastActAt = now; }
    else          { forceSleep = true; eatUntil = playUntil = petUntil = 0; }
  }
  webServer.send(200, "application/json", buildStatusJson());
}

void handleName() {
  String raw = webServer.arg("v");
  raw.trim();
  String clean = "";
  for (size_t i = 0; i < raw.length() && clean.length() < 10; i++) {
    char c = raw[i];
    if (isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_') {
      clean += (char)toupper((unsigned char)c);
    }
  }
  clean.trim();
  if (clean.length() > 0) { petName = clean; saveStats(); }
  webServer.send(200, "application/json", buildStatusJson());
}

// ----- 화면 그리기 -----
uint16_t getPetColor(int lv) {
  switch ((lv - 1) % 5) {
    case 0:  return canvas.color565(60, 220, 180);
    case 1:  return canvas.color565(80, 175, 255);
    case 2:  return canvas.color565(255, 210, 60);
    case 3:  return canvas.color565(255, 130, 175);
    default: return canvas.color565(185, 135, 255);
  }
}

uint16_t getEarColor(int lv) {
  switch ((lv - 1) % 5) {
    case 0:  return canvas.color565(30, 150, 120);
    case 1:  return canvas.color565(45, 115, 185);
    case 2:  return canvas.color565(195, 150, 30);
    case 3:  return canvas.color565(195, 80, 120);
    default: return canvas.color565(130, 85, 195);
  }
}

void drawHeart(int x, int y, int r, uint16_t col) {
  canvas.fillCircle(x - r, y, r, col);
  canvas.fillCircle(x + r, y, r, col);
  canvas.fillTriangle(x - r * 2, y + 1, x + r * 2, y + 1, x, y + r * 3, col);
}

void drawQrScreen() {
  canvas.fillScreen(TFT_BLACK);
  canvas.setTextDatum(middle_center);

  String ip = WiFi.localIP().toString();
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_YELLOW);
  canvas.drawString("SCAN WITH PHONE", CX, 34);

  canvas.fillRoundRect(64, 60, 112, 112, 6, TFT_WHITE);
  canvas.qrcode("http://" + ip, 70, 66, 100, 3);

  canvas.setTextColor(TFT_CYAN);
  canvas.drawString(ip, CX, 188);
  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(TFT_LIGHTGREY);
  canvas.drawString("Same WiFi | Press:Back", CX, 206);
  canvas.pushSprite(0, 0);
}

void drawPetScreen() {
  unsigned long now = millis();
  bool isEating   = (now < eatUntil);
  bool isPlaying  = (!isEating && now < playUntil);
  bool isPetted   = (!isEating && !isPlaying && now < petUntil);
  bool isStarving = (!isEating && !isPlaying && !isPetted && hunger <= 20);
  bool isSleeping = (!isEating && !isPlaying && !isPetted && !isStarving &&
                     (forceSleep || (now - lastActAt >= SLEEP_AFTER_MS)));
  bool isBlinking = (now < blinkEndAt);

  canvas.fillScreen(TFT_BLACK);

  // 테두리 배고픔 게이지
  canvas.fillArc(CX, CY, 116, 107, 135.0f, 405.0f, canvas.color565(35, 35, 45));
  if (hunger > 0) {
    uint16_t gaugeCol = canvas.color565(60, 230, 110);
    if (hunger <= 20)      gaugeCol = canvas.color565(255, 60, 60);
    else if (hunger <= 50) gaugeCol = canvas.color565(255, 190, 40);
    canvas.fillArc(CX, CY, 116, 107, 135.0f, 135.0f + 270.0f * (hunger / 100.0f), gaugeCol);
  }

  // 상단 이름, 레벨, 친밀도
  canvas.setTextDatum(middle_center);
  if (petName.length() <= 7) canvas.setFont(&fonts::FreeSansBold9pt7b);
  else                       canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_WHITE);
  canvas.drawString(petName, CX, 32);

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(TFT_CYAN);
  canvas.drawString(String("LV.") + level + "   LOVE " + love, CX, 49);

  for (int i = 0; i < FEEDS_PER_LEVEL; i++) {
    int dx = CX + (i - (FEEDS_PER_LEVEL - 1) / 2.0f) * 11;
    if (i < feedProgress) canvas.fillCircle(dx, 60, 2, TFT_YELLOW);
    else                  canvas.drawCircle(dx, 60, 2, TFT_DARKGREY);
  }

  // 중앙 캐릭터
  float bob = isPlaying ? -fabsf(sinf(now / 120.0f)) * 13.0f
                        : (isSleeping ? sinf(now / 700.0f) * 1.5f : sinf(now / 350.0f) * 4.0f);
  int py = CY + 10 + (int)bob;
  uint16_t bodyCol  = getPetColor(level);
  uint16_t earCol   = getEarColor(level);
  uint16_t cheekCol = canvas.color565(255, 115, 145);

  canvas.fillEllipse(CX - 18, py - 40, 10, 19, bodyCol);
  canvas.fillEllipse(CX + 18, py - 40, 10, 19, bodyCol);
  canvas.fillEllipse(CX - 18, py - 40, 5, 12, cheekCol);
  canvas.fillEllipse(CX + 18, py - 40, 5, 12, cheekCol);
  canvas.fillCircle(CX, py, 40, bodyCol);
  canvas.fillEllipse(CX - 22, py + 7, 7, 4, cheekCol);
  canvas.fillEllipse(CX + 22, py + 7, 7, 4, cheekCol);

  // 표정 & 상태
  const char* statusText = "HAPPY";
  uint16_t statusCol = canvas.color565(80, 240, 130);

  if (isEating || isPlaying || isPetted) {
    canvas.drawWideLine(CX - 21, py - 2, CX - 15, py - 9, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX - 15, py - 9, CX - 9,  py - 2, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX + 9,  py - 2, CX + 15, py - 9, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX + 15, py - 9, CX + 21, py - 2, 2.5f, TFT_BLACK);
    if (isEating) {
      canvas.fillCircle(CX, py + 11, 8, TFT_BLACK);
      canvas.fillRect(CX - 9, py + 2, 18, 9, bodyCol);
      canvas.fillCircle(CX, py + 14, 4, cheekCol);
      statusText = "YUM!"; statusCol = TFT_YELLOW;
    } else {
      canvas.drawWideLine(CX - 8, py + 9, CX, py + 15, 2.5f, TFT_BLACK);
      canvas.drawWideLine(CX, py + 15, CX + 8, py + 9, 2.5f, TFT_BLACK);
      int floatY = (now / 120) % 10;
      drawHeart(CX - 48, py - 22 - floatY, 4, canvas.color565(255, 80, 120));
      drawHeart(CX + 48, py - 28 - (10 - floatY), 4, canvas.color565(255, 80, 120));
      statusText = isPlaying ? "PLAY!" : "LOVE!";
      statusCol = isPlaying ? TFT_CYAN : canvas.color565(255, 110, 150);
    }
  } else if (isSleeping) {
    canvas.drawWideLine(CX - 21, py - 4, CX - 9, py - 4, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX + 9,  py - 4, CX + 21, py - 4, 2.5f, TFT_BLACK);
    canvas.drawCircle(CX, py + 12, 4, TFT_BLACK);
    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(TFT_CYAN);
    canvas.drawString("Zzz", CX + 38, py - 32 - ((now / 500) % 3) * 4);
    statusText = "SLEEP"; statusCol = TFT_CYAN;
  } else if (isStarving) {
    canvas.drawWideLine(CX - 21, py - 9, CX - 12, py - 4, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX - 12, py - 4, CX - 21, py + 1, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX + 21, py - 9, CX + 12, py - 4, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX + 12, py - 4, CX + 21, py + 1, 2.5f, TFT_BLACK);
    int tearY = (now / 120) % 8;
    canvas.fillCircle(CX - 24, py + 4 + tearY, 3, TFT_CYAN);
    canvas.fillCircle(CX + 24, py + 4 + tearY, 3, TFT_CYAN);
    canvas.drawWideLine(CX - 8, py + 15, CX, py + 10, 2.5f, TFT_BLACK);
    canvas.drawWideLine(CX, py + 10, CX + 8, py + 15, 2.5f, TFT_BLACK);
    statusText = "HUNGRY!"; statusCol = canvas.color565(255, 70, 70);
  } else {
    if (isBlinking) {
      canvas.drawWideLine(CX - 21, py - 4, CX - 9,  py - 4, 2.5f, TFT_BLACK);
      canvas.drawWideLine(CX + 9,  py - 4, CX + 21, py - 4, 2.5f, TFT_BLACK);
    } else {
      canvas.fillCircle(CX - 15, py - 4, 6, TFT_BLACK);
      canvas.fillCircle(CX + 15, py - 4, 6, TFT_BLACK);
      canvas.fillCircle(CX - 17, py - 6, 2, TFT_WHITE);
      canvas.fillCircle(CX + 13, py - 6, 2, TFT_WHITE);
    }
    if (hunger > 50) {
      canvas.drawWideLine(CX - 8, py + 9, CX, py + 14, 2.5f, TFT_BLACK);
      canvas.drawWideLine(CX, py + 14, CX + 8, py + 9, 2.5f, TFT_BLACK);
      statusText = "HAPPY"; statusCol = canvas.color565(80, 240, 130);
    } else {
      canvas.drawWideLine(CX - 8, py + 12, CX + 8, py + 12, 2.5f, TFT_BLACK);
      statusText = "SO-SO"; statusCol = TFT_ORANGE;
    }
  }

  // 하단 정보 (상태, 배고픔, IP)
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(statusCol);
  canvas.drawString(statusText, CX, 185);

  canvas.setFont(&fonts::Font0);
  canvas.setTextColor(TFT_LIGHTGREY);
  canvas.drawString(String("FOOD ") + hunger + "%  (Hold: QR)", CX, 200);

  canvas.setTextColor(canvas.color565(120, 130, 150));
  canvas.drawString(WiFi.localIP().toString(), CX, 213);
  canvas.pushSprite(0, 0);
}

void draw() {
  if (qrMode) drawQrScreen();
  else        drawPetScreen();
}

// ===== 메인 시작점 (전원 켤 때 1번 실행) =====
void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);   // LED 끄기
  randomSeed(esp_random());

  lcd.init();
  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    canvas.setColorDepth(8);
    canvas.createSprite(240, 240);
  }

  wifiSetupBegin(lcd, PIN_BTN);  // Wi-Fi 연결
  loadStats();                   // 저장된 레벨/이름 불러오기

  // 웹 서버 주소 등록 및 시작
  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/api/status", HTTP_GET, handleStatus);
  webServer.on("/api/action", HTTP_GET, handleAction);
  webServer.on("/api/name", HTTP_GET, handleName);
  webServer.onNotFound(handleRoot);
  webServer.begin();

  unsigned long now = millis();
  lastHungerAt = now;
  lastActAt = now;
  nextBlinkAt = now + 2000;
  draw();
}

// ===== 메인 반복문 (계속 실행) =====
void loop() {
  // 1. 버튼 처리
  int ev = wifiSetupButton();
  if (ev == BTN_SHORT) {
    if (qrMode) {
      qrMode = false;
    } else {
      unsigned long now = millis();
      forceSleep = false;
      lastActAt = now;
      petUntil = now + 2500UL;
      love++;
      saveStats();
    }
    draw();
  } else if (ev == BTN_LONG) {
    qrMode = !qrMode;   // 1초 길게 누르면 QR코드 열기/닫기
    draw();
  } else if (ev == BTN_IP) {
    draw();             // 더블클릭 IP 표시가 끝난 뒤 화면 복구
  }

  // 2. 휴대폰 웹 요청 처리
  webServer.handleClient();

  // 3. 시간 흐름에 따른 상태 변화 (millis 사용)
  unsigned long now = millis();
  if (now - lastHungerAt >= HUNGER_DROP_MS) {
    lastHungerAt = now;
    hunger = max(0, hunger - HUNGER_DROP_AMT);
    if (hunger <= 20) forceSleep = false;
  }

  if (hunger <= 20) {
    if (now - lastLedToggle >= 300) {
      lastLedToggle = now;
      ledState = !ledState;
      digitalWrite(PIN_LED, ledState ? LOW : HIGH);
    }
  } else if (ledState) {
    ledState = false;
    digitalWrite(PIN_LED, HIGH);
  }

  if (now >= nextBlinkAt && now >= blinkEndAt) {
    blinkEndAt = now + 150;
    nextBlinkAt = now + random(2500, 5500);
  }

  // 4. 화면 갱신 (33ms마다)
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    draw();
  }
  delay(1);
}