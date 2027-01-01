#include "menu_jogos.h"

#include "estufa.h"
#include "jogo_velha.h"
#include "tela.h"

namespace {

constexpr uint32_t FUNDO = 0x10161DU, FAIXA = 0x1F6F54U, TEXTO = 0xF2F4F5U;
constexpr uint32_t CINZA = 0x2A353FU;

struct Jogo {
  const char *nome;
  void (*abrir)();
  void (*redesenhar)();
  bool (*atualizar)(bool toque, bool contato, int32_t x, int32_t y);
};

bool velha(bool toque, bool, int32_t x, int32_t y) { return jogo_velha::atualizar(toque, x, y); }

const Jogo JOGOS[] = {
    {"Jogo da velha", jogo_velha::abrir, jogo_velha::redesenhar, velha},
    {"Estufa Sombria (3D)", estufa::abrir, estufa::redesenhar, estufa::atualizar},
};
constexpr int TOTAL = sizeof(JOGOS) / sizeof(JOGOS[0]);  // cabem 3 nesta tela

constexpr int X = 20, L = 280, A = 40, Y0 = 50, ESPACO = 46, VOLTAR_Y = 192;

int aberto = -1;  // -1: mostrando a lista
bool redesenho = true;

void botao(const char *s, int y, uint32_t cor) {
  tela.fillRoundRect(X, y, L, A, 6, cor);
  tela.setTextColor(TEXTO, cor);
  tela.drawString(s, X + (L - tela.textWidth(s)) / 2, y + 12);
}

void desenhar() {
  tela.startWrite();
  tela.fillScreen(FUNDO);
  tela.fillRect(0, 0, 320, 36, FAIXA);
  tela.setTextColor(TEXTO, FAIXA);
  tela.drawString("Jogos", 12, 10);
  for (int i = 0; i < TOTAL; i++) botao(JOGOS[i].nome, Y0 + i * ESPACO, FAIXA);
  botao("Voltar ao painel", VOLTAR_Y, CINZA);
  tela.endWrite();
}

}  // namespace

void menu_jogos::abrir() {
  aberto = -1;
  redesenho = true;
}

void menu_jogos::redesenhar() {
  if (aberto < 0) redesenho = true;
  else JOGOS[aberto].redesenhar();
}

bool menu_jogos::atualizar(bool toque, bool contato, int32_t x, int32_t y) {
  if (aberto >= 0) {
    if (!JOGOS[aberto].atualizar(toque, contato, x, y)) abrir();
    return true;
  }
  if (toque && x >= X && x < X + L) {
    if (y >= VOLTAR_Y && y < VOLTAR_Y + A) return false;
    for (int i = 0; i < TOTAL; i++) {
      if (y < Y0 + i * ESPACO || y >= Y0 + i * ESPACO + A) continue;
      aberto = i;
      JOGOS[i].abrir();
      return true;
    }
  }
  if (redesenho) {
    redesenho = false;
    desenhar();
  }
  return true;
}
