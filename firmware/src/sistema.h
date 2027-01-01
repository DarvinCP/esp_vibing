#pragma once
// SISTEMA: Wi-Fi, OTA, rollback e modo seguro.
// Mudanças comuns (tela, sensores, verificações) NÃO devem tocar aqui:
// é esta parte que mantém o acesso remoto à placa.
#include <ArduinoJson.h>

namespace sistema {

struct Estado {
  bool wifi = false;
  bool atualizando = false;
  int progresso = 0;         // 0 a 100, durante a atualização
  char portalRede[24] = "";  // preenchidos enquanto o portal de Wi-Fi está aberto
  char portalSenha[12] = "";
  char ip[16] = "";
  char mensagem[48] = "Iniciando";
};

void iniciar();
void batimento();          // chamar em todo loop()
bool modoSeguro();         // true após 3 travamentos seguidos: o app não roda
int versao();
Estado estado();           // cópia, segura entre tarefas
uint32_t versaoConfig();   // muda quando chega um config.json novo
bool lerConfig(JsonDocument &doc);
void verificarAgora();     // busca firmware e configuração imediatamente

}  // namespace sistema
