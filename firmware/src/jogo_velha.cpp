#include "jogo_velha.h"

#include <Arduino.h>

#include "cartao.h"
#include "cartao_util.h"
#include "tela.h"
#include "velha_logica.h"

namespace {

using namespace velha;

constexpr uint32_t FUNDO = 0x10161DU, FAIXA = 0x1F6F54U, TEXTO = 0xF2F4F5U;
constexpr uint32_t FRACO = 0x9AA7B0U, GRADE = 0x4A5864U, CINZA = 0x2A353FU;
constexpr uint32_t PERIGO = 0xB3261EU;
constexpr uint32_t COR_X = 0xFFB347U, COR_O = 0x5CC8FFU;
constexpr uint32_t ESPERA_PLACA = 500;  // ms, para a jogada da placa ser percebida

struct Botao {
  int x, y, l, a;
  const char *texto;
  bool tem(int32_t px, int32_t py) const {
    return px >= x && px < x + l && py >= y && py < y + a;
  }
};

constexpr Botao FACIL{20, 76, 136, 48, "Fácil"};
constexpr Botao DIFICIL{164, 76, 136, 48, "Difícil"};
constexpr Botao DUPLA{20, 136, 280, 44, "Dois jogadores"};
constexpr Botao VOLTAR{20, 192, 136, 36, "Voltar"};
constexpr Botao ZERAR{164, 192, 136, 36, "Zerar placar"};
constexpr Botao NOVA{228, 146, 84, 38, "Nova"};
constexpr Botao MENU{228, 192, 84, 38, "Menu"};

constexpr int TAB_X = 8, TAB_Y = 15, CASA = 70;
constexpr int LADO_X = 228, LADO_L = 84;

enum Modo : uint8_t { CONTRA_FACIL, CONTRA_DIFICIL, EM_DUPLA, MODOS };
const char *const NOMES[MODOS] = {"facil", "dificil", "dupla"};

bool escolhendo = true, redesenho = true;
Modo modo = CONTRA_FACIL;
uint8_t casas[9], vez = X, comeca = X, fim = VAZIO;
// Placar de cada modo, guardado no cartão. Sem cartão, vale até desligar a placa.
struct Placar {
  int x = 0, o = 0, empates = 0;
} placares[MODOS];
bool placarLido = false, confirmarZerar = false;
uint32_t desde = 0;  // início da vez atual

Placar &placar() { return placares[modo]; }

// Soma o placar do cartão ao da memória, uma vez só, quando o cartão aparecer.
void lerPlacar() {
  std::string t;
  cartao::Situacao c = cartao::situacao();
  if (placarLido || c == cartao::AUSENTE || c == cartao::PROCURANDO) return;
  placarLido = true;
  if (!cartao::lerSalvo("velha", t)) return;
  for (int m = 0; m < MODOS; m++) {
    std::string n = NOMES[m];
    placares[m].x += cartao_util::numero(t, (n + "_x").c_str(), 0);
    placares[m].o += cartao_util::numero(t, (n + "_o").c_str(), 0);
    placares[m].empates += cartao_util::numero(t, (n + "_empates").c_str(), 0);
  }
}

void salvarPlacar() {
  lerPlacar();
  std::string t;
  for (int m = 0; m < MODOS; m++) {
    char s[96];
    snprintf(s, sizeof(s), "%s_x %d\n%s_o %d\n%s_empates %d\n", NOMES[m], placares[m].x,
             NOMES[m], placares[m].o, NOMES[m], placares[m].empates);
    t += s;
  }
  cartao::salvar("velha", t);
}

int largura(const char *s) { return tela.textWidth(s); }

void botao(const Botao &b, uint32_t cor) {
  tela.fillRoundRect(b.x, b.y, b.l, b.a, 6, cor);
  tela.setTextColor(TEXTO, cor);
  tela.drawString(b.texto, b.x + (b.l - largura(b.texto)) / 2, b.y + (b.a - 16) / 2);
}

void escrever(const char *s, int x, int y, uint32_t cor) {
  tela.setTextColor(cor, FUNDO);
  tela.drawString(s, x, y);
}

// Linha sólida: a versão suavizada da biblioteca lê pixels do painel, o que nem
// toda placa responde bem.
void linhaGrossa(int x0, int y0, int x1, int y1, int raio, uint32_t cor) {
  float dx = x1 - x0, dy = y1 - y0, comp = sqrtf(dx * dx + dy * dy);
  if (comp < 1) return;
  int nx = lroundf(-dy / comp * raio), ny = lroundf(dx / comp * raio);
  tela.fillTriangle(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 + nx, y1 + ny, cor);
  tela.fillTriangle(x0 - nx, y0 - ny, x1 - nx, y1 - ny, x1 + nx, y1 + ny, cor);
  tela.fillCircle(x0, y0, raio, cor);
  tela.fillCircle(x1, y1, raio, cor);
}

void desenharEscolha() {
  tela.fillScreen(FUNDO);
  tela.fillRect(0, 0, 320, 36, FAIXA);
  tela.setTextColor(TEXTO, FAIXA);
  tela.drawString("Jogo da velha", 12, 10);
  escrever("Contra a placa:", 20, 50, FRACO);
  botao(FACIL, FAIXA);
  botao(DIFICIL, FAIXA);
  botao(DUPLA, FAIXA);
  botao(VOLTAR, CINZA);
  if (confirmarZerar) botao({ZERAR.x, ZERAR.y, ZERAR.l, ZERAR.a, "Confirmar?"}, PERIGO);
  else botao(ZERAR, CINZA);
}

void desenharPeca(int i) {
  int cx = TAB_X + i % 3 * CASA + CASA / 2, cy = TAB_Y + i / 3 * CASA + CASA / 2;
  if (casas[i] == X) {
    linhaGrossa(cx - 19, cy - 19, cx + 19, cy + 19, 4, COR_X);
    linhaGrossa(cx - 19, cy + 19, cx + 19, cy - 19, 4, COR_X);
  } else if (casas[i] == O) {
    tela.fillCircle(cx, cy, 24, COR_O);
    tela.fillCircle(cx, cy, 16, FUNDO);
  }
}

void desenharVencedor(int trio) {
  int a = TRIOS[trio][0], b = TRIOS[trio][2];
  linhaGrossa(TAB_X + a % 3 * CASA + CASA / 2, TAB_Y + a / 3 * CASA + CASA / 2,
                    TAB_X + b % 3 * CASA + CASA / 2, TAB_Y + b / 3 * CASA + CASA / 2, 3,
                    TEXTO);
}

// Vez ou resultado, na cor do jogador. Até 10 letras por linha.
void desenharSituacao() {
  const char *l1, *l2 = "";
  uint32_t cor = (fim ? fim : vez) == X ? COR_X : COR_O;
  if (fim == EMPATE) {
    l1 = "Empate!";
    cor = TEXTO;
  } else if (modo == EM_DUPLA) {
    l1 = fim ? "Venceu:" : "Vez de:";
    l2 = (fim ? fim : vez) == X ? "X" : "O";
  } else if (fim) {
    l1 = fim == X ? "Você" : "A placa";
    l2 = "venceu!";
  } else {
    l1 = vez == X ? "Sua vez" : "Pensando";
  }
  tela.fillRect(LADO_X, 15, LADO_L, 40, FUNDO);
  escrever(l1, LADO_X, 15, cor);
  escrever(l2, LADO_X, 37, cor);
}

void desenharPlacar() {
  char s[16];
  tela.fillRect(LADO_X, 68, LADO_L, 64, FUNDO);
  snprintf(s, sizeof(s), modo == EM_DUPLA ? "X: %d" : "Você: %d", placar().x);
  escrever(s, LADO_X, 68, COR_X);
  snprintf(s, sizeof(s), modo == EM_DUPLA ? "O: %d" : "Placa: %d", placar().o);
  escrever(s, LADO_X, 90, COR_O);
  snprintf(s, sizeof(s), "Empate: %d", placar().empates);
  escrever(s, LADO_X, 112, FRACO);
}

void desenharJogo() {
  tela.fillScreen(FUNDO);
  for (int i = 1; i < 3; i++) {
    tela.fillRect(TAB_X + i * CASA - 1, TAB_Y, 3, 3 * CASA, GRADE);
    tela.fillRect(TAB_X, TAB_Y + i * CASA - 1, 3 * CASA, 3, GRADE);
  }
  for (int i = 0; i < 9; i++) desenharPeca(i);
  int trio = -1;
  resultado(casas, &trio);
  if (trio >= 0) desenharVencedor(trio);
  desenharSituacao();
  desenharPlacar();
  botao(NOVA, FAIXA);
  botao(MENU, CINZA);
}

void novaPartida() {
  for (uint8_t &c : casas) c = VAZIO;
  fim = VAZIO;
  vez = comeca;
  comeca = outro(comeca);  // cada partida começa com um jogador diferente
  desde = millis();
  redesenho = true;
}

void comecar(Modo m) {
  modo = m;
  escolhendo = false;
  comeca = X;
  novaPartida();
}

void jogar(int i) {
  casas[i] = vez;
  int trio = -1;
  fim = resultado(casas, &trio);
  if (fim == X) placar().x++;
  else if (fim == O) placar().o++;
  else if (fim == EMPATE) placar().empates++;
  else vez = outro(vez);
  desde = millis();

  tela.startWrite();
  desenharPeca(i);
  if (trio >= 0) desenharVencedor(trio);
  desenharSituacao();
  if (fim) desenharPlacar();
  tela.endWrite();
  if (fim) salvarPlacar();
}

int casaTocada(int32_t x, int32_t y) {
  if (x < TAB_X || y < TAB_Y) return -1;
  int c = (x - TAB_X) / CASA, l = (y - TAB_Y) / CASA;
  return c < 3 && l < 3 ? l * 3 + c : -1;
}

}  // namespace

void jogo_velha::abrir() {
  lerPlacar();
  confirmarZerar = false;
  escolhendo = true;
  redesenho = true;
}

void jogo_velha::redesenhar() { redesenho = true; }

bool jogo_velha::atualizar(bool toque, int32_t x, int32_t y) {
  if (escolhendo) {
    if (toque) {
      if (FACIL.tem(x, y)) comecar(CONTRA_FACIL);
      else if (DIFICIL.tem(x, y)) comecar(CONTRA_DIFICIL);
      else if (DUPLA.tem(x, y)) comecar(EM_DUPLA);
      else if (VOLTAR.tem(x, y)) return false;
      else if (ZERAR.tem(x, y) && confirmarZerar) {
        for (Placar &p : placares) p = Placar();
        placarLido = true;  // não traz de volta o placar antigo
        salvarPlacar();
        confirmarZerar = false;
        redesenho = true;
      } else if (ZERAR.tem(x, y) || confirmarZerar) {  // tocar fora desiste
        confirmarZerar = !confirmarZerar;
        redesenho = true;
      }
    }
  } else if (toque && MENU.tem(x, y)) {
    abrir();
  } else if (toque && NOVA.tem(x, y)) {
    novaPartida();
  } else if (fim) {
    // Terminada a partida, tocar no tabuleiro começa outra. A pausa evita que um
    // toque repetido apague o resultado.
    if (toque && casaTocada(x, y) >= 0 && millis() - desde > 700) novaPartida();
  } else if (modo != EM_DUPLA && vez == O) {
    if (millis() - desde >= ESPERA_PLACA) {
      int i = escolher(casas, O, modo == CONTRA_DIFICIL,
                       [](int n) { return (int)random(n); });
      if (i >= 0) jogar(i);
    }
  } else if (toque) {
    int i = casaTocada(x, y);
    if (i >= 0 && !casas[i]) jogar(i);
  }

  if (redesenho) {
    redesenho = false;
    tela.startWrite();
    if (escolhendo) desenharEscolha();
    else desenharJogo();
    tela.endWrite();
  }
  return true;
}
