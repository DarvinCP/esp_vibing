#pragma once
// Motor do jogo "Estufa Sombria": regras e desenho 3D num quadro de 160x88 com um
// byte por ponto. Sem tela nem Arduino: dá para testar no PC.
#include <stdint.h>

namespace estufa_motor {

constexpr int LARG = 160, ALT = 88;  // a tela mostra cada ponto em 2x2
constexpr int FASES = 3;
constexpr int VIDA_MAX = 100, ENERGIA_MAX = 20;

enum Situacao : uint8_t { JOGANDO, MORREU, PASSOU };

struct Entrada {
  float giro = 0;    // -1 (esquerda) a 1 (direita)
  float frente = 0;  // -1 (ré) a 1
  bool fogo = false;
};

void novoJogo();               // vida cheia e pontos zerados
void carregarFase(int fase);   // 0 a FASES-1; mantém vida e pontos
Situacao passo(const Entrada &e, float dt);  // dt em segundos
void desenhar(uint8_t *quadro);              // LARG * ALT bytes
// Cor de cada valor do quadro, em RGB. `dor` deixa a cena avermelhada.
void cor(uint8_t valor, bool dor, uint8_t &r, uint8_t &g, uint8_t &b);

int vida();
int energia();
int pontos();
int restantes();  // pragas vivas; com zero, a saída abre
bool sentindoDor();

// Usados pelos testes
struct Posicao { float x, y, ang; };
Posicao jogador();
char mapa(int x, int y);
bool pragaViva(int i, float &x, float &y);  // false se não houver a praga i
int totalPragas();

}  // namespace estufa_motor
