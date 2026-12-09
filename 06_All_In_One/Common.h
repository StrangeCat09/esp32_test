#pragma once
#include <LovyanGFX.hpp>

const int PIN_SCLK = 4;
const int PIN_MOSI = 6;
const int PIN_DC   = 10;
const int PIN_CS   = 7;
const int PIN_RST  = 3;
const int PIN_BTN  = 9;
const int PIN_LED  = 8;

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

volatile bool netBusy = false;

inline void polarToXY(float angleDeg, float length, float &x, float &y) {
  float rad = (angleDeg - 90.0f) * DEG_TO_RAD;
  x = CX + cosf(rad) * length;
  y = CY + sinf(rad) * length;
}

inline void showMessage(const char* l1, const char* l2 = "", uint16_t c1 = TFT_WHITE) {
  canvas.fillScreen(TFT_BLACK);
  canvas.setFont(&fonts::Font2);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(c1);
  canvas.drawString(l1, CX, CY - 12);
  canvas.setTextColor(TFT_CYAN);
  canvas.drawString(l2, CX, CY + 12);
  canvas.pushSprite(0, 0);
}
