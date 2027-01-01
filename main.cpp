#include <Arduino.h>

#include "app.h"
#include "sistema.h"
#include "tela.h"

LGFX tela;

void setup() {
  Serial.begin(115200);
  sistema::iniciar();  // primeiro: garante o OTA mesmo se o resto falhar
  tela.init();
  tela.setRotation(1);
  tela.setBrightness(180);
  if (sistema::modoSeguro()) {
    tela.fillScreen(0x000000U);
    tela.setFont(&fonts::efontJA_16);
    tela.setTextColor(0xFFFFFFU);
    tela.drawString("Modo seguro", 12, 40);
    tela.drawString("O app travou 3 vezes seguidas.", 12, 72);
    tela.drawString("Aguardando um firmware corrigido.", 12, 96);
    tela.drawString("Versão atual: " + String(sistema::versao()), 12, 128);
    return;
  }
  app::iniciar();
}

void loop() {
  if (!sistema::modoSeguro()) app::atualizar();
  sistema::batimento();
  delay(5);
}
