#pragma once
// A LovyanGFX detecta sozinha o painel da ESP32-2432S028 (ILI9341 ou ST7789)
// e configura também o toque (XPT2046) e a luz de fundo.
#define LGFX_ESP32_2432S028
#include <LovyanGFX.hpp>
#include <LGFX_AUTODETECT.hpp>

extern LGFX tela;
