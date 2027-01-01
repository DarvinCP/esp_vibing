#include "estufa_motor.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace estufa_motor {
namespace {

constexpr int LADO = 16;      // fases de 16x16 casas
constexpr int MAX_OBJ = 28, MAX_ESPOROS = 10;
constexpr float PI_ = 3.14159265f;
constexpr float PLANO = 0.66f;                     // abertura da câmera
constexpr float PROJ = LARG / 2 / PLANO;           // altura de uma parede a 1 casa
constexpr float RAIO = 0.22f;                      // tamanho do jogador

// # tijolo  % metal  & vidro com trepadeiras  S saída  P início
// b besouro  f fungo  + vida  e bateria
const char *const MAPAS[FASES][LADO] = {
    {"################",
     "#P....#........#",
     "#.....#..b.....#",
     "#.....#........#",
     "###.###...&&&..#",
     "#.........&.e..#",
     "#..b......&....#",
     "#.........&&&.&&",
     "#%%%%.%%%......#",
     "#.......%......#",
     "#.+.....%..f...#",
     "#.......%......#",
     "#....b..%%.%%%%%",
     "#..............#",
     "#.........b....S",
     "################"},
    {"%%%%%%%%%%%%%%%%",
     "%P..%......b...%",
     "%...%..........%",
     "%...%..%%%%%...%",
     "%......%...%...%",
     "%...%..%.f.....%",
     "%%.%%..%...%..e%",
     "%......%%%%%...%",
     "%..b...........%",
     "%......&&.&&&&&&",
     "&&&.&&&&....b..&",
     "&..............&",
     "&..b...&.......&",
     "&......&..f..+.&",
     "&+.e...&.......&",
     "&&&&&&&&&&&&&S&&"},
    {"&&&&&&&&&&&&&&&&",
     "&P.....&...f...&",
     "&......&.......&",
     "&..&...&..b....&",
     "&..&...........&",
     "&..&&&&&&&&.&&&&",
     "&..b.......b...&",
     "&..............&",
     "&##.#####.##..e&",
     "#.......#......#",
     "#.b...+.#..f...#",
     "#.......#......#",
     "#%%%.%%%%..b..##",
     "#..............#",
     "S...b...e...+..#",
     "################"}};

enum Tipo : uint8_t { NADA, BESOURO, FUNGO, VIDA, BATERIA };

struct Objeto {
  Tipo tipo;
  float x, y;
  int8_t golpes;     // quantos tiros ainda aguenta; 0 = eliminado
  bool acordado;
  float espera;      // até o próximo ataque
  float clarao;      // pisca ao ser atingido
};

struct Esporo {
  bool ativo;
  float x, y, vx, vy;
};

// Cores básicas. Cada uma tem 8 níveis de luz: valor = cor * 8 + nível.
enum Cor : uint8_t {
  TRANSP, PRETO, BRANCO, CINZA, CINZA2, CINZA3, TIJOLO, TIJOLO2, METAL, METAL2, REBITE,
  VIDRO, VIDRO2, FOLHA, FOLHA2, CHAO, TETO, CASCO, CASCO2, OLHO, PATA, CHAPEU, CHAPEU2,
  PINTA, CAULE, VERMELHO, VERDE, AMARELO, AZUL, LARANJA, SUJO, ARMA
};
const uint8_t RGB[32][3] = {
    {0, 0, 0},       {12, 14, 18},    {245, 245, 240}, {150, 152, 150}, {118, 120, 120},
    {70, 72, 74},    {150, 96, 70},   {98, 62, 48},    {112, 128, 146}, {78, 92, 110},
    {190, 200, 210}, {92, 150, 150},  {62, 108, 112},  {70, 150, 62},   {38, 98, 42},
    {74, 62, 48},    {38, 48, 56},    {128, 58, 150},  {82, 34, 104},   {255, 214, 60},
    {50, 34, 44},    {226, 120, 48},  {164, 74, 34},   {250, 226, 180}, {206, 196, 160},
    {220, 44, 40},   {60, 210, 90},   {250, 214, 70},  {80, 180, 250},  {255, 150, 50},
    {92, 110, 40},   {96, 104, 116}};

// Figuras de 16x16 simétricas: só a metade esquerda é guardada.
const char *const FIG_BESOURO[16] = {
    ".....k..", "....k...", ".....k..", "....kkkk", "...kCCCC", "k.kCyyCC",
    ".kkCyyCk", "..kCCCCk", "k.kcCCCk", ".kkcCCCk", "..kccCCk", "k.kccCCk",
    ".kkkccck", "...kkkkk", "..k..k..", ".k..k..."};
const char *const FIG_FUNGO[16] = {
    "........", ".....HHH", "...HHHpp", "..HHHHpp", ".HppHHHH", ".HppHHHH",
    "hHHHHHHH", "hhhhhhhh", ".....tkt", ".....kyk", ".....tkt", ".....ttt",
    ".....tkk", "....tttt", "....tttt", "...ttttt"};
const char *const FIG_MORTO[16] = {
    "........", "........", "........", "........", "........", "........", "........",
    "........", "........", "........", "........", ".....s..", "..s..sss", "...sssCs",
    ".sssCsss", "..ssssss"};
const char *const FIG_VIDA[16] = {
    "........", "........", "........", "........", "........", "........", "........",
    ".....kkk", ".kkkkkkk", ".kwwwwww", ".kwwwwrr", ".kwwwwrr", ".kwwrrrr", ".kwwrrrr",
    ".kwwwwrr", ".kkkkkkk"};
const char *const FIG_BATERIA[16] = {
    "........", "........", "........", "........", "........", "........", "......gg",
    "....kkkk", "....kaaa", "....kaaA", "....kaAA", "....kAAA", "....kaaA", "....kaaA",
    "....kaaa", "....kkkk"};
const char *const FIG_ESPORO[16] = {
    "........", "........", "........", "........", ".......o", "......oo", ".....ooy",
    "....ooyy", "....ooyy", ".....ooy", "......oo", ".......o", "........", "........",
    "........", "........"};

uint8_t corDaLetra(char c) {
  switch (c) {
    case 'k': return PATA;
    case 'C': return CASCO;
    case 'c': return CASCO2;
    case 'y': return OLHO;
    case 'H': return CHAPEU;
    case 'h': return CHAPEU2;
    case 'p': return PINTA;
    case 't': return CAULE;
    case 's': return SUJO;
    case 'w': return BRANCO;
    case 'r': return VERMELHO;
    case 'g': return CINZA;
    case 'a': return AZUL;
    case 'A': return AMARELO;
    case 'o': return LARANJA;
    default: return TRANSP;
  }
}

char casas[LADO][LADO];
Objeto objetos[MAX_OBJ];
int nObjetos = 0;
Esporo esporos[MAX_ESPOROS];
float px, py, ang;
float vidaAtual = VIDA_MAX, energiaAtual = ENERGIA_MAX;
int pontosAtuais = 0;
float esperaTiro = 0, clarao = 0, dor = 0, relogio = 0, balanco = 0;
float fundo[LARG];  // distância da parede em cada coluna

bool praga(const Objeto &o) { return o.tipo == BESOURO || o.tipo == FUNGO; }

bool parede(float x, float y) {
  int i = (int)x, j = (int)y;
  if (x < 0 || y < 0 || i >= LADO || j >= LADO) return true;
  return casas[j][i] != '.';
}

bool cabe(float x, float y, float r) {
  return !parede(x - r, y - r) && !parede(x + r, y - r) && !parede(x - r, y + r) &&
         !parede(x + r, y + r);
}

// Anda e desliza ao longo das paredes.
void mover(float &x, float &y, float dx, float dy, float r) {
  if (cabe(x + dx, y, r)) x += dx;
  if (cabe(x, y + dy, r)) y += dy;
}

bool enxerga(float x0, float y0, float x1, float y1) {
  float dx = x1 - x0, dy = y1 - y0;
  int n = (int)(sqrtf(dx * dx + dy * dy) * 8) + 1;
  for (int i = 1; i < n; i++)
    if (parede(x0 + dx * i / n, y0 + dy * i / n)) return false;
  return true;
}

void ferir(float quanto) {
  vidaAtual -= quanto;
  if (vidaAtual < 0) vidaAtual = 0;
  dor = 0.25f;
}

void atirar() {
  if (esperaTiro > 0 || energiaAtual < 1) return;
  energiaAtual -= 1;
  esperaTiro = 0.32f;
  clarao = 0.09f;
  float c = cosf(ang), s = sinf(ang), perto = 1e9f;
  Objeto *alvo = nullptr;
  for (int i = 0; i < nObjetos; i++) {
    Objeto &o = objetos[i];
    if (!praga(o) || o.golpes <= 0) continue;
    float dx = o.x - px, dy = o.y - py;
    if (dx * dx + dy * dy < 36) o.acordado = true;  // ouviu o tiro
    float longe = dx * c + dy * s, lado = fabsf(-dx * s + dy * c);
    // Mira com folga: no toque é difícil apontar com precisão.
    if (longe > 0.1f && longe < perto && lado < 0.32f + longe * 0.06f &&
        enxerga(px, py, o.x, o.y)) {
      perto = longe;
      alvo = &o;
    }
  }
  if (!alvo) return;
  alvo->clarao = 0.12f;
  alvo->acordado = true;
  if (--alvo->golpes == 0) pontosAtuais += alvo->tipo == FUNGO ? 150 : 100;
}

void lancarEsporo(const Objeto &o, float dx, float dy, float dist) {
  for (Esporo &e : esporos) {
    if (e.ativo) continue;
    e = {true, o.x, o.y, dx / dist * 2.4f, dy / dist * 2.4f};
    return;
  }
}

void moverPragas(float dt) {
  for (int i = 0; i < nObjetos; i++) {
    Objeto &o = objetos[i];
    if (!praga(o) || o.golpes <= 0) continue;
    if (o.clarao > 0) o.clarao -= dt;
    if (o.espera > 0) o.espera -= dt;
    float dx = px - o.x, dy = py - o.y, dist = sqrtf(dx * dx + dy * dy);
    if (dist < 0.01f) dist = 0.01f;
    bool ve = dist < 9 && enxerga(o.x, o.y, px, py);
    if (ve && !o.acordado) {
      o.acordado = true;
      o.espera = 0.8f;  // tempo para o jogador reagir
    }
    if (!o.acordado) continue;
    if (o.tipo == FUNGO) {
      if (ve && o.espera <= 0) {
        lancarEsporo(o, dx, dy, dist);
        o.espera = 2.2f;
      }
      continue;
    }
    if (dist > 0.75f) {
      float v = 1.05f * dt / dist;
      mover(o.x, o.y, dx * v, dy * v, 0.25f);
      // Besouros não ficam uns sobre os outros.
      for (int j = 0; j < nObjetos; j++) {
        const Objeto &b = objetos[j];
        if (j == i || b.tipo != BESOURO || b.golpes <= 0) continue;
        float ex = o.x - b.x, ey = o.y - b.y, d2 = ex * ex + ey * ey;
        if (d2 > 0.0001f && d2 < 0.36f) mover(o.x, o.y, ex * dt, ey * dt, 0.25f);
      }
    } else if (ve && o.espera <= 0) {
      ferir(8);
      o.espera = 1.0f;
    }
  }
}

void moverEsporos(float dt) {
  for (Esporo &e : esporos) {
    if (!e.ativo) continue;
    e.x += e.vx * dt;
    e.y += e.vy * dt;
    float dx = e.x - px, dy = e.y - py;
    if (parede(e.x, e.y)) e.ativo = false;
    else if (dx * dx + dy * dy < 0.09f) {
      e.ativo = false;
      ferir(10);
    }
  }
}

void pegarItens() {
  for (int i = 0; i < nObjetos; i++) {
    Objeto &o = objetos[i];
    float dx = o.x - px, dy = o.y - py;
    if (dx * dx + dy * dy > 0.25f) continue;
    if (o.tipo == VIDA && vidaAtual < VIDA_MAX) {
      vidaAtual = fminf(VIDA_MAX, vidaAtual + 35);
      o.tipo = NADA;
    } else if (o.tipo == BATERIA && energiaAtual < ENERGIA_MAX) {
      energiaAtual = ENERGIA_MAX;
      o.tipo = NADA;
    }
  }
}

// Ponto (u, v) de 0 a 31 da textura de cada tipo de parede, calculado na hora.
uint8_t textura(char t, int u, int v, bool aberta) {
  switch (t) {
    case '#': {
      int linha = v / 8, uu = (u + (linha & 1) * 8) & 15;
      if (v % 8 == 7 || uu == 15) return CINZA3;
      return (uu * 7 + v * 5 + linha * 3) % 11 < 2 || v % 8 == 6 ? TIJOLO2 : TIJOLO;
    }
    case '%': {
      int a = u & 15, b = v & 15;
      if (a == 0 || b == 0) return CINZA3;
      if ((a == 3 || a == 13) && (b == 3 || b == 13)) return REBITE;
      return v > 12 && v < 16 ? AMARELO : (a == 1 || b == 1 ? METAL : METAL2);
    }
    case '&': {
      if (u % 16 == 0 || v % 16 == 0) return CINZA2;
      int rama = (u * 5 + (v * v) / 9) % 23;
      if (rama < 4) return FOLHA;
      if (rama < 6) return FOLHA2;
      return (u + v) % 16 < 3 ? VIDRO : VIDRO2;
    }
    default: {  // saída
      if (u < 3 || u > 28 || v < 3) return METAL;
      bool seta = v > 8 && v < 24 && abs(u - 16) < (v < 16 ? v - 8 : 3);
      if (seta) return aberta ? VERDE : VERMELHO;
      return (u / 4 + v / 4) & 1 ? CINZA3 : PRETO;
    }
  }
}

inline uint8_t luz(float dist, int extra) {
  int n = (int)(dist * 0.75f) + extra;
  return n > 7 ? 7 : n;
}

void desenharParedes(uint8_t *q) {
  // Teto e chão: mais escuros perto do horizonte.
  for (int y = 0; y < ALT; y++) {
    float d = PROJ / 2 / (fabsf(y - ALT / 2 + 0.5f));
    memset(q + y * LARG, (y < ALT / 2 ? TETO : CHAO) * 8 + luz(d, 0), LARG);
  }
  bool aberta = restantes() == 0;
  float dx = cosf(ang), dy = sinf(ang), cx = -dy * PLANO, cy = dx * PLANO;
  for (int col = 0; col < LARG; col++) {
    float k = 2.0f * (col + 0.5f) / LARG - 1;
    float rx = dx + cx * k, ry = dy + cy * k;
    int mx = (int)px, my = (int)py;
    float ax = rx == 0 ? 1e9f : fabsf(1 / rx), ay = ry == 0 ? 1e9f : fabsf(1 / ry);
    int ix = rx < 0 ? -1 : 1, iy = ry < 0 ? -1 : 1;
    float sx = (rx < 0 ? px - mx : mx + 1 - px) * ax;
    float sy = (ry < 0 ? py - my : my + 1 - py) * ay;
    int lado = 0;
    for (;;) {  // as bordas do mapa são sempre parede: o raio sempre para
      if (sx < sy) sx += ax, mx += ix, lado = 0;
      else sy += ay, my += iy, lado = 1;
      if (mx < 0 || my < 0 || mx >= LADO || my >= LADO || casas[my][mx] != '.') break;
    }
    float dist = lado ? sy - ay : sx - ax;
    if (dist < 0.05f) dist = 0.05f;
    fundo[col] = dist;
    char t = mx < 0 || my < 0 || mx >= LADO || my >= LADO ? '#' : casas[my][mx];
    float bate = lado ? px + dist * rx : py + dist * ry;
    int u = (int)((bate - floorf(bate)) * 32) & 31;
    float alt = PROJ / dist, topo = ALT / 2 - alt / 2;
    int y0 = topo < 0 ? 0 : (int)topo, y1 = (int)(topo + alt);
    if (y1 > ALT) y1 = ALT;
    int32_t passo = (int32_t)(32 * 65536 / alt);
    int32_t v = (int32_t)((y0 - topo) * 32 * 65536 / alt);
    uint8_t n = luz(dist, lado);
    uint8_t *p = q + y0 * LARG + col;
    int antes = -1;
    uint8_t c = 0;
    for (int y = y0; y < y1; y++, v += passo, p += LARG) {
      int vv = (v >> 16) & 31;
      if (vv != antes) c = textura(t, u, antes = vv, aberta) * 8 + n;
      *p = c;
    }
  }
}

// `altura` é o tamanho em casas; `base`, a distância do chão.
void desenharFigura(uint8_t *q, const char *const *fig, float x, float y, float altura,
                    float base, bool branco, bool acesa) {
  float dx = x - px, dy = y - py, c = cosf(ang), s = sinf(ang);
  float longe = dx * c + dy * s, lado = -dx * s + dy * c;
  if (longe < 0.25f) return;
  float tam = altura * PROJ / longe;
  float esq = LARG / 2 + lado * PROJ / longe - tam / 2;
  float topo = ALT / 2 + (0.5f - base) * PROJ / longe - tam;
  int x0 = esq < 0 ? 0 : (int)ceilf(esq), x1 = (int)fminf(LARG, esq + tam);
  int y0 = topo < 0 ? 0 : (int)ceilf(topo), y1 = (int)fminf(ALT, topo + tam);
  uint8_t n = acesa ? 0 : luz(longe, 0);
  float esc = 16 / tam;
  for (int col = x0; col < x1; col++) {
    if (longe >= fundo[col]) continue;
    int u = (int)((col - esq) * esc);
    if (u > 15) u = 15;
    if (u > 7) u = 15 - u;
    for (int lin = y0; lin < y1; lin++) {
      int v = (int)((lin - topo) * esc);
      uint8_t cor = corDaLetra(fig[v > 15 ? 15 : v][u]);
      if (cor) q[lin * LARG + col] = branco ? BRANCO * 8 : cor * 8 + n;
    }
  }
}

void desenharObjetos(uint8_t *q) {
  // Do mais longe para o mais perto.
  uint8_t ordem[MAX_OBJ];
  float d[MAX_OBJ];
  int n = 0;
  for (int i = 0; i < nObjetos; i++) {
    const Objeto &o = objetos[i];
    if (o.tipo == NADA) continue;
    float v = (o.x - px) * (o.x - px) + (o.y - py) * (o.y - py);
    int k = n++;
    for (; k > 0 && d[k - 1] < v; k--) d[k] = d[k - 1], ordem[k] = ordem[k - 1];
    d[k] = v;
    ordem[k] = i;
  }
  for (int k = 0; k < n; k++) {
    const Objeto &o = objetos[ordem[k]];
    bool pisca = o.clarao > 0;
    if (praga(o) && o.golpes <= 0) desenharFigura(q, FIG_MORTO, o.x, o.y, 0.6f, 0, false, false);
    else if (o.tipo == BESOURO)
      desenharFigura(q, FIG_BESOURO, o.x, o.y, 0.66f,
                     o.acordado ? 0.04f * fabsf(sinf(relogio * 9 + ordem[k])) : 0, pisca, false);
    else if (o.tipo == FUNGO) desenharFigura(q, FIG_FUNGO, o.x, o.y, 0.8f, 0, pisca, false);
    else desenharFigura(q, o.tipo == VIDA ? FIG_VIDA : FIG_BATERIA, o.x, o.y, 0.45f, 0, false, false);
  }
  for (const Esporo &e : esporos)
    if (e.ativo) desenharFigura(q, FIG_ESPORO, e.x, e.y, 0.4f, 0.25f, false, true);
}

void ret(uint8_t *q, int x, int y, int l, int a, uint8_t v) {
  for (int j = y < 0 ? 0 : y; j < y + a && j < ALT; j++)
    for (int i = x < 0 ? 0 : x; i < x + l && i < LARG; i++) q[j * LARG + i] = v;
}

void desenharArma(uint8_t *q) {
  for (int i = 2; i < 4; i++)  // mira
    q[ALT / 2 * LARG + 80 - i] = q[ALT / 2 * LARG + 80 + i] = q[(ALT / 2 - i) * LARG + 80] =
        q[(ALT / 2 + i) * LARG + 80] = BRANCO * 8 + 2;
  int ox = (int)(sinf(balanco * 5) * 3), oy = (int)(fabsf(cosf(balanco * 5)) * 2);
  if (clarao > 0) {
    oy += 3;
    for (int i = 0; i < 9; i++)  // losango de luz na ponta do cano
      ret(q, 80 + ox - (i < 5 ? i * 2 : (8 - i) * 2), 54 + i + oy, (i < 5 ? i : 8 - i) * 4 + 1, 1,
          (i > 2 && i < 6 ? BRANCO : AMARELO) * 8);
  }
  int x = 80 + ox, y = 62 + oy;
  ret(q, x - 4, y, 9, 10, CINZA3 * 8 + 1);
  ret(q, x - 3, y, 2, 10, REBITE * 8 + 1);
  ret(q, x - 2, y, 5, 2, PRETO * 8);
  ret(q, x - 8, y + 8, 17, 20, ARMA * 8);
  ret(q, x - 7, y + 9, 3, 18, REBITE * 8 + 2);
  // Carga restante no corpo da arma
  ret(q, x - 2, y + 11, 8, 10, PRETO * 8);
  int carga = (int)(energiaAtual * 8 / ENERGIA_MAX);
  ret(q, x - 1, y + 20 - carga, 6, carga, (carga > 2 ? VERDE : VERMELHO) * 8);
}

void desenharMapa(uint8_t *q) {
  constexpr int X = LARG - 2 * LADO - 2, Y = 2;
  bool aberta = restantes() == 0;
  for (int j = 0; j < LADO; j++)
    for (int i = 0; i < LADO; i++) {
      char c = casas[j][i];
      if (c == 'S') ret(q, X + i * 2, Y + j * 2, 2, 2, (aberta ? VERDE : VERMELHO) * 8);
      else ret(q, X + i * 2, Y + j * 2, 2, 2, c == '.' ? PRETO * 8 : CINZA3 * 8);
    }
  for (int i = 0; i < nObjetos; i++) {
    const Objeto &o = objetos[i];
    if (o.tipo == NADA || (praga(o) && o.golpes <= 0)) continue;
    q[(Y + (int)(o.y * 2)) * LARG + X + (int)(o.x * 2)] =
        (praga(o) ? LARANJA : AZUL) * 8;
  }
  int jx = X + (int)(px * 2), jy = Y + (int)(py * 2);
  q[jy * LARG + jx] = BRANCO * 8;
  int fx = X + (int)(px * 2 + cosf(ang) * 2), fy = Y + (int)(py * 2 + sinf(ang) * 2);
  if (fx >= X && fx < LARG && fy >= 0 && fy < ALT) q[fy * LARG + fx] = AMARELO * 8;
}

}  // namespace

void novoJogo() {
  vidaAtual = VIDA_MAX;
  energiaAtual = ENERGIA_MAX;
  pontosAtuais = 0;
}

void carregarFase(int fase) {
  if (fase < 0 || fase >= FASES) fase = 0;
  nObjetos = 0;
  for (Esporo &e : esporos) e.ativo = false;
  esperaTiro = clarao = dor = relogio = balanco = 0;
  energiaAtual = ENERGIA_MAX;
  px = py = 1.5f;
  ang = PI_ / 4;
  for (int j = 0; j < LADO; j++)
    for (int i = 0; i < LADO; i++) {
      char c = MAPAS[fase][j][i];
      Tipo t = c == 'b' ? BESOURO : c == 'f' ? FUNGO : c == '+' ? VIDA : c == 'e' ? BATERIA : NADA;
      if (c == 'P') px = i + 0.5f, py = j + 0.5f;
      if (t != NADA && nObjetos < MAX_OBJ)
        objetos[nObjetos++] = {t, i + 0.5f, j + 0.5f, (int8_t)(t == FUNGO ? 3 : 2), false, 0, 0};
      casas[j][i] = t != NADA || c == 'P' ? '.' : c;
    }
}

Situacao passo(const Entrada &e, float dt) {
  if (dt > 0.1f) dt = 0.1f;
  if (vidaAtual <= 0) return MORREU;
  relogio += dt;
  if (esperaTiro > 0) esperaTiro -= dt;
  if (clarao > 0) clarao -= dt;
  if (dor > 0) dor -= dt;
  // A arma se recarrega devagar: nunca se fica sem saída.
  energiaAtual = fminf(ENERGIA_MAX, energiaAtual + dt * 0.8f);

  ang += e.giro * 2.3f * dt;
  if (ang > PI_) ang -= 2 * PI_;
  if (ang < -PI_) ang += 2 * PI_;
  float v = e.frente * (e.frente < 0 ? 1.5f : 2.5f) * dt;
  mover(px, py, cosf(ang) * v, sinf(ang) * v, RAIO);
  balanco += fabsf(v);

  if (e.fogo) atirar();
  moverPragas(dt);
  moverEsporos(dt);
  pegarItens();
  if (vidaAtual <= 0) return MORREU;

  if (restantes() == 0) {  // encostar na saída aberta conclui a fase
    const float viz[4][2] = {{0.4f, 0}, {-0.4f, 0}, {0, 0.4f}, {0, -0.4f}};
    for (const float *d : viz) {
      int i = (int)(px + d[0]), j = (int)(py + d[1]);
      if (i >= 0 && j >= 0 && i < LADO && j < LADO && casas[j][i] == 'S') {
        pontosAtuais += 250 + (int)vidaAtual;
        return PASSOU;
      }
    }
  }
  return JOGANDO;
}

void desenhar(uint8_t *q) {
  desenharParedes(q);
  desenharObjetos(q);
  desenharArma(q);
  desenharMapa(q);
}

void cor(uint8_t valor, bool comDor, uint8_t &r, uint8_t &g, uint8_t &b) {
  const uint8_t *c = RGB[valor >> 3];
  int f = 256 - (valor & 7) * 29;
  r = c[0] * f >> 8;
  g = c[1] * f >> 8;
  b = c[2] * f >> 8;
  if (comDor) {
    r = r + (255 - r) / 2;
    g /= 2;
    b /= 2;
  }
}

int vida() { return (int)ceilf(vidaAtual); }
int energia() { return (int)energiaAtual; }
int pontos() { return pontosAtuais; }
bool sentindoDor() { return dor > 0; }

int restantes() {
  int n = 0;
  for (int i = 0; i < nObjetos; i++) n += praga(objetos[i]) && objetos[i].golpes > 0;
  return n;
}

Posicao jogador() { return {px, py, ang}; }
char mapa(int x, int y) { return casas[y][x]; }
int totalPragas() { return nObjetos; }
bool pragaViva(int i, float &x, float &y) {
  const Objeto &o = objetos[i];
  x = o.x;
  y = o.y;
  return praga(o) && o.golpes > 0;
}

}  // namespace estufa_motor
