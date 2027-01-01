#pragma once
// Regras e adversário do jogo da velha. Sem tela nem Arduino: dá para testar no PC.
#include <stdint.h>

namespace velha {

enum : uint8_t { VAZIO = 0, X = 1, O = 2, EMPATE = 3 };

constexpr uint8_t TRIOS[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6},
                                 {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};

inline uint8_t outro(uint8_t j) { return j == X ? O : X; }

// VAZIO enquanto o jogo continua; X, O ou EMPATE no fim. `trio` recebe o índice
// da linha vencedora.
inline uint8_t resultado(const uint8_t c[9], int *trio = nullptr) {
  for (int i = 0; i < 8; i++) {
    uint8_t a = c[TRIOS[i][0]];
    if (a && a == c[TRIOS[i][1]] && a == c[TRIOS[i][2]]) {
      if (trio) *trio = i;
      return a;
    }
  }
  for (int i = 0; i < 9; i++)
    if (!c[i]) return VAZIO;
  return EMPATE;
}

// Valor da posição para quem joga agora: positivo ganha, negativo perde.
// Vitórias rápidas valem mais.
inline int avaliar(uint8_t c[9], uint8_t vez, int livres, int alfa, int beta) {
  uint8_t r = resultado(c);
  if (r == EMPATE) return 0;
  if (r) return -(livres + 1);  // só quem acabou de jogar pode ter vencido
  for (int i = 0; i < 9; i++) {
    if (c[i]) continue;
    c[i] = vez;
    int v = -avaliar(c, outro(vez), livres - 1, -beta, -alfa);
    c[i] = VAZIO;
    if (v > alfa) alfa = v;
    if (alfa >= beta) break;
  }
  return alfa;
}

// Casa escolhida pela placa, ou -1 se não houver casa livre. `sorteio(n)` devolve
// um número de 0 a n-1. No fácil, metade das jogadas é ao acaso.
template <class Sorteio>
int escolher(uint8_t c[9], uint8_t vez, bool dificil, Sorteio sorteio) {
  int casas[9], n = 0;
  for (int i = 0; i < 9; i++)
    if (!c[i]) casas[n++] = i;
  if (!n) return -1;
  // Tabuleiro vazio: qualquer casa leva ao empate, e isso evita a busca mais longa.
  if (n == 9 || (!dificil && sorteio(2) == 0)) return casas[sorteio(n)];
  int melhores[9], m = 0, maior = -100;
  for (int i = 0; i < n; i++) {
    c[casas[i]] = vez;
    int v = -avaliar(c, outro(vez), n - 1, -100, 100);
    c[casas[i]] = VAZIO;
    if (v > maior) maior = v, m = 0;
    if (v == maior) melhores[m++] = casas[i];
  }
  return melhores[sorteio(m)];
}

}  // namespace velha
