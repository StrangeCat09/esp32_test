#include <LovyanGFX.hpp>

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
LGFX_Sprite canvas(&lcd);

const int CX = 120, CY = 120;

enum Mood { NORMAL, HAPPY, ANGRY, SLEEPY, SURPRISED, MOOD_COUNT };
const char* MOOD_NAMES[] = {"NORMAL", "HAPPY", "ANGRY", "SLEEPY", "SURPRISED"};
Mood mood = NORMAL;

uint16_t irisColor(Mood m) {
  switch (m) {
    case HAPPY:     return lcd.color565(255, 170, 0);
    case ANGRY:     return lcd.color565(230, 30, 30);
    case SLEEPY:    return lcd.color565(120, 90, 200);
    case SURPRISED: return lcd.color565(0, 220, 120);
    default:        return lcd.color565(0, 150, 255);
  }
}

float lookX = 0, lookY = 0;
float targetX = 0, targetY = 0;
float blink = 0;
int   blinkDir = 0;
unsigned long nextLookAt = 0, nextBlinkAt = 0;
unsigned long moodChangedAt = 0;

void drawEye() {
  canvas.fillScreen(TFT_BLACK);

  canvas.fillCircle(CX, CY, 119, lcd.color565(235, 235, 240));

  int irisR  = (mood == SURPRISED) ? 48 : 62;
  int pupilR = (mood == SURPRISED) ? 12 : (mood == HAPPY ? 30 : 24);
  int ix = CX + (int)lookX, iy = CY + (int)lookY;
  uint16_t ic = irisColor(mood);

  canvas.fillCircle(ix, iy, irisR, ic);

  canvas.fillCircle(ix, iy, irisR - 10, canvas.color565(
      ((ic >> 11) & 0x1F) * 8 * 7 / 10, ((ic >> 5) & 0x3F) * 4 * 7 / 10, (ic & 0x1F) * 8 * 7 / 10));
  for (int a = 0; a < 360; a += 15) {
    float r = a * DEG_TO_RAD;
    canvas.drawLine(ix + cosf(r) * (pupilR + 4), iy + sinf(r) * (pupilR + 4),
                    ix + cosf(r) * (irisR - 3),  iy + sinf(r) * (irisR - 3), ic);
  }
  canvas.drawCircle(ix, iy, irisR, TFT_BLACK);
  canvas.fillCircle(ix, iy, pupilR, TFT_BLACK);

  canvas.fillCircle(ix - irisR / 3, iy - irisR / 3, 9, TFT_WHITE);
  canvas.fillCircle(ix + irisR / 4, iy + irisR / 4, 4, TFT_WHITE);

  int lidTop = 0;
  int lidBottom = 0;
  if (mood == SLEEPY) lidTop = 95;
  if (mood == HAPPY)  lidBottom = 85;

  lidTop    = lidTop    + (int)((CY - lidTop) * blink);
  lidBottom = lidBottom + (int)((CY - lidBottom) * blink);

  if (lidTop > 0) {
    canvas.fillRect(0, 0, 240, lidTop, TFT_BLACK);
    canvas.fillEllipse(CX, lidTop, 140, 18, TFT_BLACK);
  }
  if (lidBottom > 0) {
    canvas.fillRect(0, 240 - lidBottom, 240, lidBottom, TFT_BLACK);
    if (mood == HAPPY && blink < 0.5f)
      canvas.fillEllipse(CX, 240 - lidBottom + 10, 130, 45, TFT_BLACK);
    else
      canvas.fillEllipse(CX, 240 - lidBottom, 140, 18, TFT_BLACK);
  }
  if (mood == ANGRY) {

    canvas.fillTriangle(0, 0, 240, 0, 240, 120, TFT_BLACK);
    canvas.fillTriangle(0, 0, 240, 120, 0, 55, TFT_BLACK);
  }

  if (millis() - moodChangedAt < 1500) {
    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.drawString(MOOD_NAMES[mood], CX, 225);
  }

  canvas.pushSprite(0, 0);
}

void updateMotion() {
  unsigned long now = millis();

  if (now > nextLookAt) {
    float range = (mood == SLEEPY) ? 20 : 45;
    targetX = random(-100, 101) / 100.0f * range;
    targetY = random(-100, 101) / 100.0f * range * 0.7f;
    if (random(4) == 0) { targetX = 0; targetY = 0; }
    nextLookAt = now + (mood == SLEEPY ? random(1500, 4000) : random(600, 2500));
  }

  float speed = (mood == SLEEPY) ? 0.05f : (mood == SURPRISED ? 0.4f : 0.2f);
  lookX += (targetX - lookX) * speed;
  lookY += (targetY - lookY) * speed;

  if (blinkDir == 0 && now > nextBlinkAt) blinkDir = 1;
  if (blinkDir != 0) {
    float bs = (mood == SLEEPY) ? 0.06f : 0.25f;
    blink += blinkDir * bs;
    if (blink >= 1) { blink = 1; blinkDir = -1; }
    if (blink <= 0) {
      blink = 0; blinkDir = 0;
      nextBlinkAt = now + random(2000, 6000);
      if (random(5) == 0) nextBlinkAt = now + 150;
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);
  randomSeed(esp_random());

  lcd.init();
  canvas.setColorDepth(16);
  if (!canvas.createSprite(240, 240)) {
    Serial.println("16bit sprite failed -> 8bit");
    canvas.setColorDepth(8);
    canvas.createSprite(240, 240);
  }
  nextBlinkAt = millis() + 2000;
}

void loop() {

  static bool lastBtn = false;
  bool btn = digitalRead(PIN_BTN) == LOW;
  if (btn && !lastBtn) {
    mood = (Mood)((mood + 1) % MOOD_COUNT);
    moodChangedAt = millis();
    nextLookAt = 0;
    Serial.printf("Mood: %s\n", MOOD_NAMES[mood]);
  }
  lastBtn = btn;

  updateMotion();
  drawEye();
  delay(10);
}
