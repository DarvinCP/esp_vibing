#pragma once
// Jogo da velha na tela de toque: contra a placa (fácil ou difícil) ou em dupla.
#include <stdint.h>

namespace jogo_velha {
void abrir();      // mostra a escolha do modo
void redesenhar(); // a tela foi usada por outra coisa: desenhar tudo de novo
// Chamar em todo loop() com o jogo aberto. `toque` é verdadeiro só no início de
// cada toque. Devolve false quando o jogador volta ao painel.
bool atualizar(bool toque, int32_t x, int32_t y);
}
