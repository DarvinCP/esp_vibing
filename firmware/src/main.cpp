#include <Arduino.h>

#include "app.h"
#include "sistema.h"
#include "tela.h"

void setup() {
  Serial.begin(115200);
  sistema::iniciar();  // primeiro: garante o OTA mesmo se o resto falhar
  iniciarTela();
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
  verificarTrocaDePainel();
  delay(5);
}
