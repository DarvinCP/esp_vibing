#pragma once
// ARQUIVOS: acesso ao cartão micro SD pelo navegador, na mesma rede Wi-Fi.
// O servidor só fica ligado enquanto a tela "Arquivos" está aberta.
#include <stdint.h>

namespace arquivos_sd {

void abrir();
void redesenhar();
bool estavaAberto();  // a placa reiniciou sozinha com a tela "Arquivos" aberta
bool atualizar(bool toque, int32_t x, int32_t y);  // false: voltar ao painel

}  // namespace arquivos_sd
