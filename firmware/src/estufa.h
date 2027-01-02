#pragma once
// "Estufa Sombria": tela, toque e fases. Figuras e fases
// vêm do cartão (/jogos/estufa); o recorde fica em /salvos. As regras e o 3D ficam em estufa_motor.
#include <stdint.h>

namespace estufa {
void abrir();
void redesenhar();  // a tela foi usada por outra coisa: desenhar tudo de novo
// Chamar em todo loop() com o jogo aberto. `toque` é verdadeiro só no início de cada
// toque; `contato`, enquanto o dedo está na tela. Devolve false para sair.
bool atualizar(bool toque, bool contato, int32_t x, int32_t y);
}
