#include "estufa.h"

#include <Arduino.h>

#include "cartao.h"
#include "cartao_util.h"
#include "estufa_motor.h"
#include "tela.h"

namespace {

namespace motor = estufa_motor;

constexpr uint32_t FUNDO = 0x10161DU, FAIXA = 0x1F6F54U, TEXTO = 0xF2F4F5U;
constexpr uint32_t FRACO = 0x9AA7B0U, CINZA = 0x2A353FU, PERIGO = 0xB3261EU;
constexpr uint32_t CARGA = 0x50B4FAU;
constexpr int CENA_A = motor::ALT * 2;  // 176 linhas; abaixo fica o painel
constexpr int MAX_FASES = 50;
constexpr const char *PASTA = "/jogos/estufa/";
constexpr int FAIXA_LINHAS = 4;         // linhas do quadro enviadas por vez

enum Tela : uint8_t { TITULO, CENA, MORTE, FASE_OK, VITORIA, SEM_MEMORIA, SEM_DADOS };

struct Botao {
  int x, y, l, a;
  const char *texto;
  bool tem(int32_t px, int32_t py) const {
    return px >= x && px < x + l && py >= y && py < y + a;
  }
};

constexpr Botao JOGAR{20, 192, 180, 40, "Jogar"};
constexpr Botao SAIR{212, 192, 88, 40, "Sair"};
constexpr Botao PAUSA{4, 184, 64, 50, "Sair"};
constexpr Botao FOGO{212, 180, 104, 58, "FOGO"};

Tela atual = TITULO;
bool redesenho = true;
int fase = 0, fases = 0;  // as fases são os arquivos fase1.txt, fase2.txt... do cartão
int recorde = 0;
bool recordeLido = false, recordeNovo = false;
uint32_t dadosVistos = 0;
cartao::Situacao cartaoVisto = cartao::PROCURANDO;
char comErro[20] = "";    // arquivo que não pôde ser usado
uint32_t ultimo = 0, desde = 0;
// Reservados só com o jogo aberto, para deixar a memória livre para a atualização.
uint8_t *quadro = nullptr;
lgfx::swap565_t *linhas = nullptr;
lgfx::swap565_t paleta[2][256];
int vistaVida = -1, vistaCarga = -1, vistoResto = -1, vistosPontos = -1;

void liberar() {
  free(quadro);
  free(linhas);
  quadro = nullptr;
  linhas = nullptr;
}

bool reservar() {
  if (!quadro) quadro = (uint8_t *)malloc(motor::LARG * motor::ALT);
  if (!linhas)
    linhas = (lgfx::swap565_t *)malloc(motor::LARG * 2 * FAIXA_LINHAS * 2 *
                                       sizeof(lgfx::swap565_t));
  if (quadro && linhas) return true;
  liberar();
  return false;
}

void montarPaleta() {
  for (int d = 0; d < 2; d++)
    for (int i = 0; i < 256; i++) {
      uint8_t r, g, b;
      motor::cor(i, d, r, g, b);
      paleta[d][i].set(r, g, b);
    }
}

void escrever(const char *s, int x, int y, uint32_t cor, uint32_t fundo = FUNDO) {
  tela.setTextColor(cor, fundo);
  tela.drawString(s, x, y);
}

void botao(const Botao &b, uint32_t cor) {
  tela.fillRoundRect(b.x, b.y, b.l, b.a, 6, cor);
  escrever(b.texto, b.x + (b.l - tela.textWidth(b.texto)) / 2, b.y + (b.a - 16) / 2, TEXTO,
           cor);
}

void pagina(const char *titulo, uint32_t cor) {
  tela.fillScreen(FUNDO);
  tela.fillRect(0, 0, 320, 36, cor);
  escrever(titulo, 12, 10, TEXTO, cor);
}

void botoes(const char *continuar) {
  botao({JOGAR.x, JOGAR.y, JOGAR.l, JOGAR.a, continuar}, FAIXA);
  botao(SAIR, CINZA);
}

void mostrarRecorde(int y) {
  char s[24];
  snprintf(s, sizeof(s), "Recorde: %d", recorde);
  escrever(recordeNovo ? "Novo recorde!" : s, 12, y, recordeNovo ? TEXTO : FRACO);
}

void paginaSemDados() {
  char s[40];
  pagina("Estufa Sombria", PERIGO);
  if (cartao::situacao() == cartao::AUSENTE || cartao::situacao() == cartao::PROCURANDO) {
    escrever("Cartão SD não encontrado.", 12, 56, TEXTO);
    escrever("As fases do jogo ficam nele.", 12, 84, FRACO);
    escrever("Use um cartão em FAT32.", 12, 108, FRACO);
  } else if (comErro[0]) {
    snprintf(s, sizeof(s), "Não consegui usar %s.", comErro);
    escrever(s, 12, 56, TEXTO);
    escrever("Corrija o arquivo no GitHub.", 12, 84, FRACO);
  } else {
    escrever("Faltam os dados do jogo.", 12, 56, TEXTO);
    escrever("A placa baixa sozinha pelo", 12, 84, FRACO);
    escrever("Wi-Fi. Aguarde alguns minutos.", 12, 108, FRACO);
  }
  botoes("Tentar de novo");
}

void desenharPagina() {
  char s[40];
  switch (atual) {
    case TITULO:
      pagina("Estufa Sombria", FAIXA);
      if (recorde) {
        snprintf(s, sizeof(s), "Recorde: %d", recorde);
        escrever(s, 308 - tela.textWidth(s), 10, TEXTO, FAIXA);
      }
      escrever("Pragas gigantes tomaram a estufa.", 12, 48, TEXTO);
      escrever("Elimine todas para abrir a saída.", 12, 68, TEXTO);
      escrever("Segure o dedo na cena:", 12, 98, FRACO);
      escrever("no alto anda, embaixo recua,", 12, 118, FRACO);
      escrever("dos lados vira. FOGO atira.", 12, 138, FRACO);
      escrever("Verde no mapa: saída aberta.", 12, 162, FRACO);
      botoes("Jogar");
      break;
    case MORTE:
      pagina("As pragas venceram", PERIGO);
      snprintf(s, sizeof(s), "Você chegou à fase %d de %d.", fase + 1, fases);
      escrever(s, 12, 64, TEXTO);
      snprintf(s, sizeof(s), "Pontos: %d", motor::pontos());
      escrever(s, 12, 92, TEXTO);
      mostrarRecorde(120);
      botoes("Tentar de novo");
      break;
    case FASE_OK:
      snprintf(s, sizeof(s), "Fase %d concluída", fase + 1);
      pagina(s, FAIXA);
      snprintf(s, sizeof(s), "Pontos: %d", motor::pontos());
      escrever(s, 12, 64, TEXTO);
      escrever("A próxima tem mais pragas.", 12, 92, FRACO);
      botoes("Próxima fase");
      break;
    case VITORIA:
      pagina("A estufa está salva!", FAIXA);
      snprintf(s, sizeof(s), "Pontuação final: %d", motor::pontos());
      escrever(s, 12, 64, TEXTO);
      escrever("Você eliminou todas as pragas.", 12, 92, FRACO);
      mostrarRecorde(120);
      botoes("Jogar de novo");
      break;
    case SEM_DADOS:
      paginaSemDados();
      break;
    default:
      pagina("Estufa Sombria", PERIGO);
      escrever("Falta memória livre agora.", 12, 64, TEXTO);
      escrever("Reinicie a placa e tente de novo.", 12, 92, FRACO);
      botoes("Tentar de novo");
  }
}

void barra(int y, int valor, int maximo, uint32_t cor) {
  int l = 84 * valor / maximo;
  tela.fillRect(120, y, l, 12, cor);
  tela.fillRect(120 + l, y, 84 - l, 12, CINZA);
}

// Só redesenha o que mudou desde a última vez.
void desenharPainel(bool tudo) {
  char s[24];
  if (tudo) {
    tela.fillRect(0, CENA_A, 320, 240 - CENA_A, FUNDO);
    botao(PAUSA, CINZA);
    botao(FOGO, PERIGO);
    escrever("Vida", 76, 180, FRACO);
    escrever("Carga", 76, 198, FRACO);
    vistaVida = vistaCarga = vistoResto = vistosPontos = -1;
  }
  if (motor::vida() != vistaVida) {
    vistaVida = motor::vida();
    barra(182, vistaVida, motor::VIDA_MAX, vistaVida > 30 ? FAIXA : PERIGO);
  }
  if (motor::energia() != vistaCarga) {
    vistaCarga = motor::energia();
    barra(200, vistaCarga, motor::ENERGIA_MAX, CARGA);
  }
  if (motor::restantes() != vistoResto || motor::pontos() != vistosPontos) {
    vistoResto = motor::restantes();
    vistosPontos = motor::pontos();
    if (vistoResto) snprintf(s, sizeof(s), "Faltam %-9d", vistoResto);
    else snprintf(s, sizeof(s), "Ache a saída!   ");
    escrever(s, 76, 219, TEXTO);
  }
}

// Envia o quadro ampliado em 2x, algumas linhas por vez.
void enviarCena() {
  const lgfx::swap565_t *p = paleta[motor::sentindoDor()];
  constexpr int L = motor::LARG * 2;
  tela.setAddrWindow(0, 0, L, CENA_A);
  for (int y = 0; y < motor::ALT; y += FAIXA_LINHAS) {
    lgfx::swap565_t *d = linhas;
    for (int j = 0; j < FAIXA_LINHAS; j++) {
      const uint8_t *o = quadro + (y + j) * motor::LARG;
      for (int i = 0; i < motor::LARG; i++) d[2 * i] = d[2 * i + 1] = p[o[i]];
      memcpy(d + L, d, L * sizeof(*d));
      d += 2 * L;
    }
    tela.writePixels(linhas, L * 2 * FAIXA_LINHAS);
  }
}

void mostrar(Tela t) {
  atual = t;
  redesenho = true;
  desde = ultimo = millis();
}

void caminhoFase(int f, char *s, size_t n) { snprintf(s, n, "%sfase%d.txt", PASTA, f + 1); }

// Figuras, número de fases e recorde. Falso: não dá para jogar ainda.
bool carregarDados() {
  dadosVistos = cartao::versaoDados();
  cartaoVisto = cartao::situacao();
  comErro[0] = 0;
  fases = 0;
  std::string t;
  if (!recordeLido && cartao::lerSalvo("estufa", t)) {
    recorde = max(recorde, cartao_util::numero(t, "recorde", 0));
    recordeLido = true;
  }
  char s[40];
  snprintf(s, sizeof(s), "%sfiguras.txt", PASTA);
  if (!cartao::ler(s, t)) return false;
  if (!motor::carregarFiguras(t.data(), t.size())) {
    strlcpy(comErro, "figuras.txt", sizeof(comErro));
    return false;
  }
  for (; fases < MAX_FASES; fases++) {
    caminhoFase(fases, s, sizeof(s));
    if (!cartao::existe(s)) break;
  }
  return fases > 0;
}

void mostrarTitulo() { mostrar(carregarDados() ? TITULO : SEM_DADOS); }

void iniciarFase(int f) {
  fase = f;
  char s[40];
  caminhoFase(f, s, sizeof(s));
  std::string t;
  if (!cartao::ler(s, t)) {
    mostrar(SEM_DADOS);
  } else if (!motor::carregarFase(t.data(), t.size())) {
    snprintf(comErro, sizeof(comErro), "fase%d.txt", f + 1);
    mostrar(SEM_DADOS);
  } else {
    mostrar(CENA);
  }
}

void terminar(Tela t) {
  recordeNovo = motor::pontos() > recorde;
  if (recordeNovo) {
    recorde = motor::pontos();
    cartao::salvar("estufa", "recorde " + std::to_string(recorde) + "\n");
  }
  mostrar(t);
}

float limitar(float v) { return v < -1 ? -1 : v > 1 ? 1 : v; }

// O dedo na cena funciona como um manche: o centro é parado, e quanto mais longe
// dele, mais rápido.
motor::Entrada lerControles(bool contato, int32_t x, int32_t y) {
  motor::Entrada e;
  if (!contato) return e;
  if (y >= CENA_A) {
    e.fogo = x >= FOGO.x - 4;
    return e;
  }
  float dx = (x - 160) / 110.0f, dy = (CENA_A / 2 - y) / 55.0f;
  if (fabsf(dx) > 0.18f) e.giro = limitar(dx);
  if (fabsf(dy) > 0.25f) e.frente = limitar(dy);
  return e;
}

}  // namespace

void estufa::abrir() {
  montarPaleta();
  if (reservar()) mostrarTitulo();
  else mostrar(SEM_MEMORIA);
}

void estufa::redesenhar() {
  redesenho = true;
  ultimo = millis();
}

bool estufa::atualizar(bool toque, bool contato, int32_t x, int32_t y) {
  if (atual == CENA) {
    if (toque && PAUSA.tem(x, y)) {
      mostrarTitulo();
    } else {
      uint32_t agora = millis();
      float dt = (agora - ultimo) / 1000.0f;
      ultimo = agora;
      motor::Situacao s = motor::passo(lerControles(contato, x, y), dt);
      if (s == motor::MORREU) terminar(MORTE);
      else if (s == motor::PASSOU && fase + 1 < fases) mostrar(FASE_OK);
      else if (s == motor::PASSOU) terminar(VITORIA);
    }
  } else if (toque && millis() - desde > 500) {  // ignora o toque que vinha do jogo
    if (SAIR.tem(x, y)) {
      liberar();
      cartao::pausar(false);
      return false;
    }
    if (JOGAR.tem(x, y)) {
      if (atual == FASE_OK) iniciarFase(fase + 1);
      else if (atual == SEM_MEMORIA) abrir();
      else if (atual == SEM_DADOS) {
        cartao::buscarAgora();
        mostrarTitulo();
      }
      else {
        motor::novoJogo();
        iniciarFase(0);
      }
    }
  }

  // Chegaram dados novos, ou o cartão entrou ou saiu, com uma página aberta.
  if ((atual == TITULO || atual == SEM_DADOS) &&
      (cartao::versaoDados() != dadosVistos ||
       (atual == SEM_DADOS && cartao::situacao() != cartaoVisto)))
    mostrarTitulo();
  cartao::pausar(atual == CENA);

  if (atual == CENA) {
    motor::desenhar(quadro);
    tela.startWrite();
    enviarCena();
    desenharPainel(redesenho);
    tela.endWrite();
  } else if (redesenho) {
    tela.startWrite();
    desenharPagina();
    tela.endWrite();
  }
  redesenho = false;
  return true;
}
