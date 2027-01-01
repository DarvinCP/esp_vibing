#pragma once
// Tela da ESP32-2432S028. Há placas com painel ILI9341 e com ST7789: a escolha é
// feita em iniciarTela() e pode ser trocada com um toque curto no botão BOOT.
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

class LGFX : public lgfx::LGFX_Device {
 public:
  void configurar(bool st7789);

 private:
  lgfx::Panel_ILI9341 ili_;
  lgfx::Panel_ST7789 st_;
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM luz_;
  lgfx::Touch_XPT2046 toque_;
};

extern LGFX tela;

void iniciarTela();
void verificarTrocaDePainel();  // chamar em todo loop()
