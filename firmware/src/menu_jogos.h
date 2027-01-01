#pragma once
// Lista de jogos. Para incluir outro, acrescente uma linha em JOGOS (menu_jogos.cpp).
#include <stdint.h>

namespace menu_jogos {
void abrir();
void redesenhar();
// Chamar em todo loop() com o menu ou um jogo aberto. Devolve false ao voltar ao painel.
bool atualizar(bool toque, bool contato, int32_t x, int32_t y);
}
