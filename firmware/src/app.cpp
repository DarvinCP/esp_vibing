// APP: o que aparece na tela e as verificações. É este arquivo que muda no dia a dia.
#include "app.h"

#include <Arduino.h>

#include "arquivos_sd.h"
#include "menu_jogos.h"
#include "sistema.h"
#include "tela.h"

namespace {

constexpr int PINO_LUZ = 34;  // sensor de luz (LDR) da própria placa
constexpr int BOTAO_Y = 142, BOTAO_A = 32;
constexpr int JOGOS_X = 12, JOGOS_L = 80;
constexpr int ARQUIVOS_X = 100, ARQUIVOS_L = 100;
constexpr int VERIFICAR_X = 208, VERIFICAR_L = 100;

// Cores em RGB888
constexpr uint32_t FUNDO = 0x10161DU, FAIXA = 0x1F6F54U, TEXTO = 0xF2F4F5U;
constexpr uint32_t FRACO = 0x9AA7B0U, ALERTA = 0xB3261EU;

JsonDocument config;
uint32_t configVista = 0;
String desenhado;  // evita redesenhar quando nada mudou
bool jogando = false;
bool emArquivos = false;

void escrever(const String &s, int x, int y, uint32_t cor, uint32_t fundo) {
  tela.setTextColor(cor, fundo);
  tela.drawString(s, x, y);
}

void telaPortal(const sistema::Estado &e) {
  tela.fillScreen(FUNDO);
  escrever("Configurar o Wi-Fi", 12, 16, TEXTO, FUNDO);
  escrever("1. No celular, conecte na rede:", 12, 56, FRACO, FUNDO);
  escrever(e.portalRede, 28, 78, TEXTO, FUNDO);
  escrever("2. Use a senha:", 12, 108, FRACO, FUNDO);
  escrever(e.portalSenha, 28, 130, TEXTO, FUNDO);
  escrever("3. Abra 192.168.4.1 e escolha", 12, 160, FRACO, FUNDO);
  escrever("a sua rede.", 28, 182, FRACO, FUNDO);
}

void telaAtualizando(const sistema::Estado &e) {
  tela.fillScreen(FUNDO);
  escrever("Atualizando o firmware", 12, 80, TEXTO, FUNDO);
  tela.drawRect(12, 112, 296, 20, FRACO);
  tela.fillRect(14, 114, 292 * e.progresso / 100, 16, FAIXA);
  escrever("Não desligue a placa", 12, 146, FRACO, FUNDO);
}

void telaPrincipal(const sistema::Estado &e, int luz, bool alerta) {
  tela.fillScreen(FUNDO);
  tela.fillRect(0, 0, 320, 36, alerta ? ALERTA : FAIXA);
  escrever(alerta ? (config["luz"]["mensagem"] | "Alerta") : (config["titulo"] | "CYD"),
           12, 10, TEXTO, alerta ? ALERTA : FAIXA);
  int y = 50;
  for (JsonVariant linha : config["linhas"].as<JsonArray>()) {
    if (y > 140) break;
    escrever(linha | "", 12, y, TEXTO, FUNDO);
    y += 24;
  }
  if (config["luz"]["mostrar"] | false)
    escrever("Sensor de luz: " + String(luz), 12, 180, FRACO, FUNDO);
  escrever("v" + String(sistema::versao()) + "  " + (e.wifi ? e.ip : "sem Wi-Fi"),
           12, 200, FRACO, FUNDO);
  escrever(e.mensagem, 12, 220, FRACO, FUNDO);
  tela.fillRoundRect(JOGOS_X, BOTAO_Y, JOGOS_L, BOTAO_A, 6, FAIXA);
  escrever("Jogos", JOGOS_X + 20, BOTAO_Y + 8, TEXTO, FAIXA);
  tela.fillRoundRect(ARQUIVOS_X, BOTAO_Y, ARQUIVOS_L, BOTAO_A, 6, FAIXA);
  escrever("Arquivos", ARQUIVOS_X + 18, BOTAO_Y + 8, TEXTO, FAIXA);
  tela.fillRoundRect(VERIFICAR_X, BOTAO_Y, VERIFICAR_L, BOTAO_A, 6, FAIXA);
  escrever("Verificar", VERIFICAR_X + 14, BOTAO_Y + 8, TEXTO, FAIXA);
}

// Verdadeiro só no início de cada toque. Exige 60 ms sem contato antes de aceitar
// outro: a tela resistiva pode falhar por um instante com o dedo ainda apoiado.
// `contato` fica verdadeiro enquanto o dedo está na tela, com a última posição lida.
bool novoToque(int32_t &x, int32_t &y, bool &contato) {
  static bool apoiado = false;
  static uint32_t visto = 0;
  static int32_t ux = 0, uy = 0;
  if (tela.getTouch(&x, &y)) {
    visto = millis();
    ux = x;
    uy = y;
    contato = true;
    bool novo = !apoiado;
    apoiado = true;
    return novo;
  }
  if (apoiado && millis() - visto > 60) apoiado = false;
  x = ux;
  y = uy;
  contato = apoiado;
  return false;
}

bool noBotao(int32_t x, int32_t y, int bx, int bl) {
  return x >= bx && x < bx + bl && y >= BOTAO_Y && y < BOTAO_Y + BOTAO_A;
}

}  // namespace

void app::iniciar() {
  tela.setFont(&fonts::efontJA_16);
  // Reiniciou sozinha no meio do uso: reabre o acesso, para um download poder continuar.
  if (arquivos_sd::estavaAberto()) {
    emArquivos = true;
    arquivos_sd::abrir();
  }
}

void app::atualizar() {
  static uint32_t ultimo = 0;
  int32_t x = 0, y = 0;
  bool contato = false, toque = novoToque(x, y, contato);

  sistema::Estado e = sistema::estado();
  // As telas do sistema têm prioridade sobre os jogos.
  bool telaDoSistema = e.portalRede[0] || e.atualizando;
  if (jogando && !telaDoSistema) {
    if (desenhado.length()) {  // voltou de uma tela do sistema
      desenhado = "";
      menu_jogos::redesenhar();
    }
    jogando = menu_jogos::atualizar(toque, contato, x, y);
  } else if (emArquivos && !telaDoSistema) {
    if (desenhado.length()) {
      desenhado = "";
      arquivos_sd::redesenhar();
    }
    emArquivos = arquivos_sd::atualizar(toque, x, y);
  } else if (toque && !telaDoSistema) {
    if (noBotao(x, y, VERIFICAR_X, VERIFICAR_L)) sistema::verificarAgora();
    if (noBotao(x, y, JOGOS_X, JOGOS_L)) {
      jogando = true;
      desenhado = "";
      menu_jogos::abrir();
      return;
    }
    if (noBotao(x, y, ARQUIVOS_X, ARQUIVOS_L)) {
      emArquivos = true;
      desenhado = "";
      arquivos_sd::abrir();
      return;
    }
  }

  if (millis() - ultimo < 200) return;
  ultimo = millis();

  uint32_t v = sistema::versaoConfig();
  if (v != configVista && sistema::lerConfig(config)) {
    configVista = v;
    tela.setBrightness(constrain(config["brilho"] | 180, 10, 255));
  }

  if ((jogando || emArquivos) && !telaDoSistema) return;

  // Atualiza a leitura a cada 2 s para a tela não piscar.
  static uint32_t ultimaLuz = 0;
  static int luz = 0;
  if (!ultimaLuz || millis() - ultimaLuz > 2000) {
    luz = analogRead(PINO_LUZ) / 50 * 50;
    ultimaLuz = millis();
  }
  bool alerta = luz > (config["luz"]["alerta_acima_de"] | 99999);

  String chave = String(v) + "|" + luz + "|" + e.wifi + "|" + e.ip + "|" + e.mensagem +
                 "|" + e.atualizando + "|" + e.progresso + "|" + e.portalRede;
  if (chave == desenhado) return;
  desenhado = chave;

  tela.startWrite();
  if (e.portalRede[0]) telaPortal(e);
  else if (e.atualizando) telaAtualizando(e);
  else telaPrincipal(e, luz, alerta);
  tela.endWrite();
}
