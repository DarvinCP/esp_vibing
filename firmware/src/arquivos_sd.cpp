#include "arquivos_sd.h"

#include <Arduino.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <diskio_impl.h>
#include <esp_http_server.h>
#include <esp_system.h>
#include <ff.h>
#include <mbedtls/base64.h>
#include <sd_diskio.h>

#include <memory>
#include <new>

#include "arquivos_pagina.h"
#include "arquivos_util.h"
#include "arquivos_zip.h"
#include "sistema.h"
#include "tela.h"

using namespace arquivos_util;

// Acesso direto ao cartão, da biblioteca SD; não aparecem no cabeçalho dela.
DSTATUS ff_sd_initialize(uint8_t pdrv);
DSTATUS ff_sd_status(uint8_t pdrv);
DRESULT ff_sd_read(uint8_t pdrv, uint8_t *buffer, DWORD sector, UINT count);
DRESULT ff_sd_write(uint8_t pdrv, const uint8_t *buffer, DWORD sector, UINT count);
DRESULT ff_sd_ioctl(uint8_t pdrv, uint8_t cmd, void *buff);

namespace {

// Cartão no segundo SPI (VSPI); a tela usa o outro.
constexpr int SD_CLK = 18, SD_MISO = 19, SD_MOSI = 23, SD_CS = 5;
constexpr size_t BLOCO = 4096;
constexpr int MAX_NIVEIS = 12;  // pastas dentro de pastas, no zip

constexpr uint32_t FUNDO = 0x10161DU, FAIXA = 0x1F6F54U, TEXTO = 0xF2F4F5U;
constexpr uint32_t FRACO = 0x9AA7B0U, CINZA = 0x2A353FU, PERIGO = 0xB3261EU;
constexpr int FORMATAR_Y = 142;  // mesma largura e altura do botão Voltar
constexpr int VOLTAR_X = 20, VOLTAR_L = 280, VOLTAR_Y = 196, VOLTAR_A = 36;

// A página só pede; quem confirma é o toque na tela da placa.
enum Formato { F_NADA, F_PEDIDO, F_CONFIRMADO, F_FORMATANDO, F_PRONTO, F_CANCELADO, F_FALHOU };
constexpr uint32_t PRAZO_FORMATO_MS = 60000;

enum Situacao { SEM_WIFI, ABRINDO, SEM_CARTAO, PRONTO, ERRO };

volatile bool aberto = false;      // a tela quer o servidor ligado
volatile bool tarefaViva = false;
volatile Situacao situacao = ABRINDO;
volatile uint32_t tamanhoMB = 0;
volatile bool montado = false;     // só muda com `cartao` em mãos
SemaphoreHandle_t cartao = nullptr;
char senha[12] = "";               // sorteada uma vez e guardada na placa
char autorizacao[48] = "";         // cabeçalho que o navegador deve mandar
String desenhado;
volatile Formato formato = F_NADA;
volatile uint32_t pedidoEm = 0;
char resultado[120] = "";          // escrito antes de mudar `formato`

// Fica na memória que sobrevive a um reinício (mas não à falta de energia).
constexpr uint32_t MARCA_ABERTO = 0x5DCA4D01;
RTC_NOINIT_ATTR uint32_t marca;

// --- Respostas HTTP -------------------------------------------------------

esp_err_t responder(httpd_req_t *r, const char *status, const char *texto) {
  httpd_resp_set_status(r, status);
  httpd_resp_set_type(r, "text/plain; charset=utf-8");
  return httpd_resp_sendstr(r, texto);
}

// Erro com corpo ainda por ler: fecha a conexão em vez de receber o resto.
esp_err_t recusar(httpd_req_t *r, const char *status, const char *texto) {
  responder(r, status, texto);
  return r->content_len ? ESP_FAIL : ESP_OK;
}

bool autorizado(httpd_req_t *r) {
  char h[64];
  if (httpd_req_get_hdr_value_str(r, "Authorization", h, sizeof(h)) == ESP_OK &&
      !strcmp(h, autorizacao))
    return true;
  vTaskDelay(pdMS_TO_TICKS(300));  // atrasa quem tenta adivinhar a senha
  httpd_resp_set_hdr(r, "WWW-Authenticate", "Basic realm=\"Cartao SD\"");
  recusar(r, "401 Unauthorized", "Informe o usuário e a senha mostrados na tela da placa.");
  return false;
}

// Outro site aberto no navegador não consegue mandar este cabeçalho.
bool pedidoDaPagina(httpd_req_t *r) {
  if (httpd_req_get_hdr_value_len(r, "X-SD")) return true;
  recusar(r, "403 Forbidden", "Pedido recusado.");
  return false;
}

bool lerCaminho(httpd_req_t *r, std::string &p, bool *ver = nullptr) {
  char q[520], v[520];
  if (httpd_req_get_url_query_str(r, q, sizeof(q)) == ESP_OK &&
      httpd_query_key_value(q, "p", v, sizeof(v)) == ESP_OK) {
    p = decodificar(v);
    if (ver) *ver = httpd_query_key_value(q, "ver", v, sizeof(v)) == ESP_OK;
    if (caminhoValido(p)) return true;
  }
  recusar(r, "400 Bad Request", "Nome inválido ou longo demais.");
  return false;
}

// Segura o cartão durante um pedido, para ninguém desmontá-lo no meio.
struct Uso {
  Uso() { xSemaphoreTake(cartao, portMAX_DELAY); }
  ~Uso() { xSemaphoreGive(cartao); }
};

bool temCartao(httpd_req_t *r) {
  if (montado) return true;
  recusar(r, "503 Service Unavailable", "Cartão não encontrado. Confira o encaixe e o formato (FAT32).");
  return false;
}

// Dá vez às outras tarefas durante trabalhos longos.
void respirar() {
  static uint32_t ultima = 0;
  if (millis() - ultima < 20) return;
  vTaskDelay(1);
  ultima = millis();
}

// Lê uma pasta direto do sistema de arquivos. O openNextFile() do Arduino procura
// cada arquivo desde o começo da pasta: com milhares de fotos, a placa travava.
struct Pasta {
  FF_DIR d;
  bool ok;
  explicit Pasta(const std::string &p) { ok = f_opendir(&d, ("0:" + p).c_str()) == FR_OK; }
  ~Pasta() {
    if (ok) f_closedir(&d);
  }
  // 1: leu um item; 0: acabou; -1: erro
  int proximo(FILINFO &i) {
    if (f_readdir(&d, &i) != FR_OK) return -1;
    return i.fname[0] ? 1 : 0;
  }
};

// Por que a placa ligou desta vez, para achar a causa se ela voltar a reiniciar.
const char *motivoReinicio() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "ligada na energia";
    case ESP_RST_SW: return "atualização ou comando";
    case ESP_RST_PANIC: return "erro no programa";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "programa travado";
    case ESP_RST_BROWNOUT: return "queda de energia";
    default: return "outro";
  }
}

// --- Pedidos --------------------------------------------------------------

esp_err_t pagina(httpd_req_t *r) {
  if (!autorizado(r)) return ESP_OK;
  httpd_resp_set_type(r, "text/html; charset=utf-8");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
  return httpd_resp_send(r, PAGINA, sizeof(PAGINA) - 1);
}

esp_err_t listar(httpd_req_t *r) {
  std::string p;
  if (!autorizado(r) || !lerCaminho(r, p)) return ESP_OK;
  Uso uso;
  if (!temCartao(r)) return ESP_OK;
  Pasta d(p);
  if (!d.ok) return responder(r, "404 Not Found", "Pasta não encontrada.");
  static FILINFO f;  // só a tarefa do servidor usa
  static char diagnostico[96];
  snprintf(diagnostico, sizeof(diagnostico), "v%d; reinicio %d; ligada ha %u min; memoria minima %u KB",
           sistema::versao(), (int)esp_reset_reason(), (unsigned)(millis() / 60000),
           (unsigned)(esp_get_minimum_free_heap_size() / 1024));
  httpd_resp_set_hdr(r, "X-Placa", diagnostico);
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  std::string s = "[";
  bool primeiro = true;
  while (aberto) {
    int lido = d.proximo(f);
    if (lido < 0) return ESP_FAIL;
    if (!lido) break;
    bool pasta = f.fattrib & AM_DIR;
    if (!primeiro) s += ',';
    primeiro = false;
    s += "{\"n\":" + json(f.fname) + ",\"d\":" + (pasta ? "1" : "0") + ",\"v\":" +
         (!pasta && tipoVisivel(f.fname) ? "1" : "0") + ",\"t\":" +
         String((uint32_t)f.fsize).c_str() + "}";
    if (s.size() > 1000) {
      if (httpd_resp_send_chunk(r, s.data(), s.size()) != ESP_OK) return ESP_FAIL;
      s.clear();
    }
    respirar();
  }
  s += "]";
  if (httpd_resp_send_chunk(r, s.data(), s.size()) != ESP_OK) return ESP_FAIL;
  return httpd_resp_send_chunk(r, nullptr, 0);
}

bool enviarTudo(httpd_req_t *r, const char *d, size_t n) {
  while (n) {
    int k = httpd_send(r, d, n);
    if (k <= 0) return false;
    d += k;
    n -= k;
  }
  return true;
}

esp_err_t baixar(httpd_req_t *r) {
  std::string p;
  bool ver = false;
  if (!autorizado(r) || !lerCaminho(r, p, &ver)) return ESP_OK;
  Uso uso;
  if (!temCartao(r)) return ESP_OK;
  File f = SD.open(p.c_str());
  if (!f || f.isDirectory()) return responder(r, "404 Not Found", "Arquivo não encontrado.");
  std::unique_ptr<char[]> b(new (std::nothrow) char[BLOCO]);
  if (!b) return responder(r, "500 Internal Server Error", "Memória insuficiente.");

  // Cabeçalho à mão: assim o navegador sabe o tamanho e mostra o progresso.
  const char *tipo = ver ? tipoVisivel(p) : nullptr;
  size_t falta = f.size();
  int n = snprintf(b.get(), BLOCO,
                   "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %u\r\n"
                   "Content-Disposition: %s\r\nX-Content-Type-Options: nosniff\r\n"
                   "Cache-Control: no-store\r\n\r\n",
                   tipo ? tipo : "application/octet-stream", (unsigned)falta,
                   tipo ? "inline" : "attachment");
  if (!enviarTudo(r, b.get(), n)) return ESP_FAIL;
  while (falta) {
    size_t k = f.read((uint8_t *)b.get(), falta < BLOCO ? falta : BLOCO);
    if (!aberto || k == 0 || !enviarTudo(r, b.get(), k)) return ESP_FAIL;
    falta -= k;
    respirar();
  }
  return ESP_OK;
}

// --- Pasta inteira, em .zip ---

// `caminho` e `nome` terminam em "/". Os dois são reaproveitados para poupar memória.
bool percorrer(std::string &caminho, std::string &nome, int nivel,
               const arquivos_zip::Visita &visita) {
  if (nivel > MAX_NIVEIS) return false;
  Pasta d(caminho.size() > 1 ? caminho.substr(0, caminho.size() - 1) : caminho);
  if (!d.ok) return false;
  static FILINFO f;  // só a tarefa do servidor usa; copiado antes de entrar na subpasta
  size_t nc = caminho.size(), nn = nome.size();
  while (aberto) {
    int lido = d.proximo(f);
    if (lido < 0) return false;
    if (!lido) return true;
    arquivos_zip::Item i;
    i.pasta = f.fattrib & AM_DIR;
    i.tamanho = i.pasta ? 0 : f.fsize;
    i.data = f.fdate ? (uint32_t)f.fdate << 16 | f.ftime : arquivos_zip::DATA_VAZIA;
    std::string parte = f.fname;
    respirar();
    if (nivel == 0 && parte == "System Volume Information") continue;  // lixo do Windows
    if (i.pasta) parte += '/';
    i.nome = nome + parte;
    if (!visita(i)) return false;
    if (i.pasta) {
      caminho += parte;
      nome += parte;
      bool ok = percorrer(caminho, nome, nivel + 1, visita);
      caminho.resize(nc);
      nome.resize(nn);
      if (!ok) return false;
    }
  }
  return false;
}

arquivos_zip::Percorrer percurso(const std::string &p) {
  return [p](const arquivos_zip::Visita &v) {
    std::string caminho = p == "/" ? p : p + "/", nome;
    return percorrer(caminho, nome, 0, v);
  };
}

// Mede a pasta; se não der para baixar, responde o motivo e retorna falso.
bool planejarPasta(httpd_req_t *r, const std::string &p, arquivos_zip::Plano &plano) {
  {
    File d;
    if (p == "/" || SD.exists(p.c_str())) d = SD.open(p.c_str());
    if (!d || !d.isDirectory()) {
      responder(r, "404 Not Found", "Pasta não encontrada.");
      return false;
    }
  }
  bool ok = arquivos_zip::planejar(percurso(p), plano);
  if (plano.itens > arquivos_zip::MAX_ITENS)
    responder(r, "413 Payload Too Large", "Pasta com mais de 4000 itens. Baixe as subpastas separadamente.");
  else if (!ok)
    responder(r, "500 Internal Server Error", "Não consegui ler a pasta (ou há pastas demais umas dentro das outras).");
  else if (plano.total > 0xFFFFFFFFULL)
    responder(r, "413 Payload Too Large", "Pasta com mais de 4 GB. Baixe as subpastas separadamente.");
  else
    return true;
  return false;
}

esp_err_t medirPasta(httpd_req_t *r) {
  std::string p;
  if (!autorizado(r) || !lerCaminho(r, p)) return ESP_OK;
  Uso uso;
  arquivos_zip::Plano plano;
  if (!temCartao(r) || !planejarPasta(r, p, plano)) return ESP_OK;
  char b[64];
  snprintf(b, sizeof(b), "{\"n\":%u,\"t\":%u}", (unsigned)plano.arquivos, (unsigned)plano.conteudo);
  httpd_resp_set_type(r, "application/json");
  return httpd_resp_sendstr(r, b);
}

esp_err_t baixarPasta(httpd_req_t *r) {
  std::string p;
  if (!autorizado(r) || !lerCaminho(r, p)) return ESP_OK;
  Uso uso;
  arquivos_zip::Plano plano;
  if (!temCartao(r) || !planejarPasta(r, p, plano)) return ESP_OK;
  std::unique_ptr<char[]> b(new (std::nothrow) char[BLOCO]);
  if (!b) return responder(r, "500 Internal Server Error", "Memória insuficiente.");
  int n = snprintf(b.get(), BLOCO,
                   "HTTP/1.1 200 OK\r\nContent-Type: application/zip\r\nContent-Length: %u\r\n"
                   "Content-Disposition: attachment\r\nCache-Control: no-store\r\n\r\n",
                   (unsigned)plano.total);
  if (!enviarTudo(r, b.get(), n)) return ESP_FAIL;
  std::string raiz = p == "/" ? p : p + "/";
  bool ok = arquivos_zip::gerar(
      percurso(p),
      [&](const arquivos_zip::Item &i, const arquivos_zip::Saida &sai) {
        File f = SD.open((raiz + i.nome).c_str());
        if (!f) return false;
        uint32_t falta = i.tamanho;
        while (falta) {
          size_t k = f.read((uint8_t *)b.get(), falta < BLOCO ? falta : BLOCO);
          if (!aberto || k == 0 || !sai(b.get(), k)) return false;
          falta -= k;
          respirar();
        }
        return true;
      },
      [&](const char *d, size_t k) { return enviarTudo(r, d, k); });
  return ok ? ESP_OK : ESP_FAIL;  // ESP_FAIL corta a conexão: o navegador acusa a falha
}

// O corpo do pedido é o próprio arquivo. Grava com outro nome e só troca no fim:
// um envio interrompido não estraga o arquivo que já existia.
esp_err_t receber(httpd_req_t *r) {
  std::string p;
  if (!autorizado(r) || !pedidoDaPagina(r) || !lerCaminho(r, p))
    return r->content_len ? ESP_FAIL : ESP_OK;
  Uso uso;
  if (!temCartao(r)) return ESP_FAIL;
  {
    File atual;
    if (SD.exists(p.c_str())) atual = SD.open(p.c_str());
    if (p == "/" || (atual && atual.isDirectory()))
      return recusar(r, "409 Conflict", "Já existe uma pasta com esse nome.");
  }
  std::string parcial = p + ".parcial";
  std::unique_ptr<char[]> b(new (std::nothrow) char[BLOCO]);
  if (!b) return recusar(r, "500 Internal Server Error", "Memória insuficiente.");
  File f = SD.open(parcial.c_str(), FILE_WRITE);
  if (!f) return recusar(r, "500 Internal Server Error", "Não consegui criar o arquivo no cartão.");

  const char *erro = nullptr;
  size_t falta = r->content_len, cheio = 0;
  int esperas = 0;
  while (falta && !erro) {
    size_t quer = BLOCO - cheio;
    int n = httpd_req_recv(r, b.get() + cheio, falta < quer ? falta : quer);
    if (!aberto) {
      erro = "A tela \"Arquivos\" foi fechada na placa.";
    } else if (n == HTTPD_SOCK_ERR_TIMEOUT && ++esperas < 4) {
      continue;
    } else if (n <= 0) {
      erro = "A conexão caiu durante o envio.";
    } else {
      esperas = 0;
      falta -= n;
      cheio += n;
      if (cheio == BLOCO || !falta) {  // blocos cheios: o cartão grava mais rápido
        if (f.write((uint8_t *)b.get(), cheio) != cheio) erro = "Falha ao gravar. O cartão pode estar cheio.";
        cheio = 0;
      }
      respirar();
    }
  }
  f.close();
  if (!erro) {  // o fechamento também grava: confere o tamanho final
    File g = SD.open(parcial.c_str());
    if (!g || g.size() != r->content_len) erro = "Falha ao gravar. O cartão pode estar cheio.";
  }
  if (erro) {
    SD.remove(parcial.c_str());
    responder(r, "500 Internal Server Error", erro);
    return ESP_FAIL;
  }
  if (SD.exists(p.c_str())) SD.remove(p.c_str());
  if (!SD.rename(parcial.c_str(), p.c_str()))
    return responder(r, "500 Internal Server Error", "Gravei, mas não consegui dar o nome final (ficou .parcial).");
  return responder(r, "200 OK", "ok");
}

esp_err_t criarPasta(httpd_req_t *r) {
  std::string p;
  if (!autorizado(r) || !pedidoDaPagina(r) || !lerCaminho(r, p)) return ESP_OK;
  Uso uso;
  if (!temCartao(r)) return ESP_OK;
  if (SD.exists(p.c_str())) return responder(r, "409 Conflict", "Esse nome já existe.");
  if (!SD.mkdir(p.c_str())) return responder(r, "500 Internal Server Error", "Não consegui criar a pasta.");
  return responder(r, "200 OK", "ok");
}

esp_err_t apagar(httpd_req_t *r) {
  std::string p;
  if (!autorizado(r) || !pedidoDaPagina(r) || !lerCaminho(r, p)) return ESP_OK;
  Uso uso;
  if (!temCartao(r)) return ESP_OK;
  if (p == "/" || !SD.exists(p.c_str())) return responder(r, "404 Not Found", "Não encontrado.");
  bool pasta;
  {
    File f = SD.open(p.c_str());
    pasta = f && f.isDirectory();
  }
  if (pasta ? SD.rmdir(p.c_str()) : SD.remove(p.c_str())) return responder(r, "200 OK", "ok");
  return responder(r, "500 Internal Server Error",
                   pasta ? "Só dá para apagar uma pasta vazia." : "Não consegui apagar.");
}

esp_err_t pedirFormato(httpd_req_t *r) {
  if (!autorizado(r) || !pedidoDaPagina(r)) return ESP_OK;
  if (formato == F_CONFIRMADO || formato == F_FORMATANDO)
    return responder(r, "409 Conflict", "O cartão já está sendo formatado.");
  pedidoEm = millis();
  formato = F_PEDIDO;
  return responder(r, "200 OK", "ok");
}

// Não usa o cartão: responde mesmo durante a formatação.
esp_err_t verFormato(httpd_req_t *r) {
  if (!autorizado(r)) return ESP_OK;
  static const char *const NOMES[] = {"nada", "pedido", "formatando", "formatando",
                                      "pronto", "cancelado", "falhou"};
  Formato f = formato;
  std::string s = std::string("{\"e\":\"") + NOMES[f] + "\",\"m\":" +
                  json(f == F_PRONTO || f == F_FALHOU ? resultado : "") + "}";
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, s.data(), s.size());
}

// --- Cartão e servidor ----------------------------------------------------

void cuidarDoCartao() {
  if (xSemaphoreTake(cartao, 0) != pdTRUE) return;  // em uso: está funcionando
  static uint8_t setor[512];
  if (montado && !SD.readRAW(setor, 0)) montado = false;  // foi retirado
  if (!montado) {
    SD.end();
    montado = SD.begin(SD_CS, SPI, 16000000, "/sd", 4) || SD.begin(SD_CS, SPI, 4000000, "/sd", 4);
    if (montado) tamanhoMB = SD.cardSize() / (1024 * 1024);
  }
  situacao = montado ? PRONTO : SEM_CARTAO;
  xSemaphoreGive(cartao);
}

// Informa blocos de 4 MB, para os dados começarem alinhados aos blocos físicos do
// cartão. A biblioteca informa 1 setor, o que deixa a gravação mais lenta.
DRESULT ioctlAlinhado(unsigned char pdrv, unsigned char cmd, void *b) {
  if (cmd != GET_BLOCK_SIZE) return ff_sd_ioctl(pdrv, cmd, b);
  *(DWORD *)b = 8192;
  return RES_OK;
}

// Grava, lê e confere 1 MB no cartão recém-formatado.
bool testarCartao(uint32_t &grava, uint32_t &le) {
  constexpr int BLOCOS = 256;
  const char *nome = "/teste.tmp";
  std::unique_ptr<uint8_t[]> b(new (std::nothrow) uint8_t[BLOCO]);
  if (!b) return false;
  File f = SD.open(nome, FILE_WRITE);
  bool ok = f;
  uint32_t t = millis();
  for (int i = 0; ok && i < BLOCOS; i++) {
    memset(b.get(), i * 7 + 1, BLOCO);
    ok = f.write(b.get(), BLOCO) == BLOCO;
    respirar();
  }
  if (f) f.close();
  grava = 1024000 / (millis() - t + 1);
  if (ok) f = SD.open(nome);
  ok = ok && f;
  t = millis();
  for (int i = 0; ok && i < BLOCOS; i++) {
    ok = f.read(b.get(), BLOCO) == BLOCO;
    for (size_t k = 0; ok && k < BLOCO; k++) ok = b[k] == (uint8_t)(i * 7 + 1);
    respirar();
  }
  if (f) f.close();
  le = 1024000 / (millis() - t + 1);
  SD.remove(nome);
  return ok;
}

// FAT32 com blocos de 32 KB: menos consultas à tabela em arquivos grandes.
// Funciona também com cartões que a placa não lê, como os exFAT.
void formatar() {
  xSemaphoreTake(cartao, portMAX_DELAY);
  formato = F_FORMATANDO;
  SD.end();
  montado = false;
  FRESULT res = FR_NOT_READY;
  uint8_t pdrv = sdcard_init(SD_CS, &SPI, 16000000);
  if (pdrv != 0xFF) {
    static const ff_diskio_impl_t ALINHADO = {ff_sd_initialize, ff_sd_status, ff_sd_read,
                                              ff_sd_write, ioctlAlinhado};
    ff_diskio_register(pdrv, &ALINHADO);
    constexpr UINT TRABALHO = 8192;
    char disco[3] = {(char)('0' + pdrv), ':', 0};
    std::unique_ptr<uint8_t[]> b(new (std::nothrow) uint8_t[TRABALHO]);
    res = FR_NOT_ENOUGH_CORE;
    if (b) {
      res = f_mkfs(disco, FM_FAT32, 32768, b.get(), TRABALHO);
      // Cartões pequenos (até uns 2 GB) não aceitam blocos desse tamanho.
      if (res == FR_MKFS_ABORTED) res = f_mkfs(disco, FM_FAT | FM_FAT32, 0, b.get(), TRABALHO);
    }
    sdcard_uninit(pdrv);
  }
  uint32_t grava = 0, le = 0;
  Formato fim = F_FALHOU;
  if (res == FR_OK) {
    montado = SD.begin(SD_CS, SPI, 16000000, "/sd", 4) || SD.begin(SD_CS, SPI, 4000000, "/sd", 4);
    if (!montado) {
      strlcpy(resultado, "Formatei, mas não consegui abrir o cartão depois.", sizeof(resultado));
    } else if (!testarCartao(grava, le)) {
      strlcpy(resultado, "Formatei, mas o teste de gravação falhou. O cartão pode estar com defeito.",
              sizeof(resultado));
    } else {
      snprintf(resultado, sizeof(resultado), "Gravação: %u KB/s. Leitura: %u KB/s.",
               (unsigned)grava, (unsigned)le);
      fim = F_PRONTO;
    }
  } else {
    snprintf(resultado, sizeof(resultado), "Não consegui formatar (erro %d). Confira o encaixe do cartão.",
             (int)res);
  }
  if (montado) tamanhoMB = SD.cardSize() / (1024 * 1024);
  situacao = montado ? PRONTO : SEM_CARTAO;
  formato = fim;
  xSemaphoreGive(cartao);
}

httpd_handle_t ligarServidor() {
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.task_priority = 1;
  c.stack_size = 12288;  // o zip entra em pastas dentro de pastas
  // Núcleo 1: no 0, ocupar o processador por 5 s reinicia a placa (watchdog).
  c.core_id = 1;
  c.send_wait_timeout = 30;  // tolera falhas curtas do Wi-Fi sem perder o download
  c.max_open_sockets = 4;
  c.max_uri_handlers = 12;
  c.lru_purge_enable = true;
  httpd_handle_t h = nullptr;
  if (httpd_start(&h, &c) != ESP_OK) return nullptr;
  auto rota = [&](const char *uri, httpd_method_t m, esp_err_t (*f)(httpd_req_t *)) {
    httpd_uri_t u = {};
    u.uri = uri;
    u.method = m;
    u.handler = f;
    httpd_register_uri_handler(h, &u);
  };
  rota("/", HTTP_GET, pagina);
  rota("/api/lista", HTTP_GET, listar);
  rota("/api/baixar", HTTP_GET, baixar);
  rota("/api/medir", HTTP_GET, medirPasta);
  rota("/api/zip", HTTP_GET, baixarPasta);
  rota("/api/enviar", HTTP_POST, receber);
  rota("/api/pasta", HTTP_POST, criarPasta);
  rota("/api/apagar", HTTP_POST, apagar);
  rota("/api/formatar", HTTP_GET, verFormato);
  rota("/api/formatar", HTTP_POST, pedirFormato);
  return h;
}

// Existe só enquanto a tela está aberta; ao sair, devolve a memória aos jogos.
void tarefa(void *) {
  httpd_handle_t servidor = nullptr;
  SPI.begin(SD_CLK, SD_MISO, SD_MOSI, SD_CS);
  // A consulta ao GitHub, no núcleo 0, faz contas pesadas de HTTPS. Junto com o tráfego
  // de um download, pode passar de 5 s sem folga, e a proteção contra travamento
  // reinicia a placa. Ela volta a valer quando o acesso é desligado.
  disableCore0WDT();
  WiFi.setSleep(false);  // conexão mais rápida e estável enquanto há acesso
  while (aberto) {
    if (!servidor && sistema::estado().wifi) servidor = ligarServidor();
    if (!sistema::estado().wifi) situacao = SEM_WIFI;
    else if (!servidor) situacao = ERRO;
    else cuidarDoCartao();
    for (int i = 0; i < 30 && aberto && formato != F_CONFIRMADO; i++) vTaskDelay(pdMS_TO_TICKS(100));
    if (aberto && formato == F_CONFIRMADO) formatar();
  }
  if (servidor) httpd_stop(servidor);  // espera o pedido em andamento terminar
  if (montado) SD.end();
  montado = false;
  WiFi.setSleep(true);
  enableCore0WDT();
  tarefaViva = false;
  vTaskDelete(nullptr);
}

void prepararSenha() {
  if (senha[0]) return;
  Preferences p;
  p.begin("arquivos");
  if (p.getString("senha", senha, sizeof(senha)) != 9) {  // 8 números e o fim do texto
    snprintf(senha, sizeof(senha), "%08u", (unsigned)(esp_random() % 100000000));
    p.putString("senha", senha);
  }
  p.end();
  char par[24];
  int n = snprintf(par, sizeof(par), "sd:%s", senha);
  strcpy(autorizacao, "Basic ");
  size_t fim = 0;
  mbedtls_base64_encode((unsigned char *)autorizacao + 6, sizeof(autorizacao) - 6, &fim,
                        (const unsigned char *)par, n);
}

// --- Tela -----------------------------------------------------------------

void escrever(const String &s, int x, int y, uint32_t cor) {
  tela.setTextColor(cor, FUNDO);
  tela.drawString(s, x, y);
}

void desenhar(Situacao s, const String &ip) {
  tela.startWrite();
  tela.fillScreen(FUNDO);
  tela.fillRect(0, 0, 320, 36, FAIXA);
  tela.setTextColor(TEXTO, FAIXA);
  tela.drawString("Arquivos do cartão", 12, 10);
  if (s == SEM_WIFI) {
    escrever("Sem Wi-Fi. Aguardando a conexão.", 12, 60, TEXTO);
  } else if (s == ERRO) {
    escrever("Não consegui ligar o servidor.", 12, 60, TEXTO);
    escrever("Reinicie a placa e tente de novo.", 12, 84, FRACO);
  } else {
    escrever("No navegador, na mesma rede, abra:", 12, 46, FRACO);
    escrever("http://" + ip, 28, 68, TEXTO);
    escrever("Usuário: sd", 12, 98, TEXTO);
    escrever("Senha: " + String(senha), 12, 120, TEXTO);
    if (s == PRONTO) {
      escrever("Cartão pronto: " + String(tamanhoMB / 1024.0f, 1) + " GB", 12, 146, FRACO);
      escrever(String("Reinício: ") + motivoReinicio(), 12, 168, FRACO);
    } else if (s == SEM_CARTAO) {
      escrever("Cartão não encontrado.", 12, 148, TEXTO);
      escrever("Confira o encaixe. Use FAT32.", 12, 170, FRACO);
    } else {
      escrever("Procurando o cartão...", 12, 150, FRACO);
    }
  }
  tela.fillRoundRect(VOLTAR_X, VOLTAR_Y, VOLTAR_L, VOLTAR_A, 6, CINZA);
  tela.setTextColor(TEXTO, CINZA);
  const char *v = "Voltar e desligar o acesso";
  tela.drawString(v, VOLTAR_X + (VOLTAR_L - tela.textWidth(v)) / 2, VOLTAR_Y + 10);
  tela.endWrite();
}

void botaoLargo(const char *s, int y, uint32_t cor) {
  tela.fillRoundRect(VOLTAR_X, y, VOLTAR_L, VOLTAR_A, 6, cor);
  tela.setTextColor(TEXTO, cor);
  tela.drawString(s, VOLTAR_X + (VOLTAR_L - tela.textWidth(s)) / 2, y + 10);
}

void desenharFormato(bool pergunta) {
  tela.startWrite();
  tela.fillScreen(FUNDO);
  tela.fillRect(0, 0, 320, 36, PERIGO);
  tela.setTextColor(TEXTO, PERIGO);
  tela.drawString("Formatar o cartão", 12, 10);
  if (pergunta) {
    escrever("Isso apaga TODOS os arquivos", 12, 54, TEXTO);
    escrever("do cartão. Não dá para desfazer.", 12, 78, TEXTO);
    escrever("O pedido vale por 1 minuto.", 12, 108, FRACO);
    botaoLargo("Apagar tudo e formatar", FORMATAR_Y, PERIGO);
    botaoLargo("Cancelar", VOLTAR_Y, CINZA);
  } else {
    escrever("Formatando...", 12, 80, TEXTO);
    escrever("Não desligue a placa nem", 12, 112, FRACO);
    escrever("retire o cartão.", 12, 136, FRACO);
  }
  tela.endWrite();
}

// Verdadeiro enquanto a tela de formatação estiver na frente da tela normal.
bool telaFormato(bool toque, int32_t x, int32_t y) {
  static Formato mostrado = F_NADA;
  static uint32_t desde = 0;
  Formato f = formato;
  if (f != F_PEDIDO && f != F_CONFIRMADO && f != F_FORMATANDO) {
    if (mostrado != F_NADA) desenhado = "";
    mostrado = F_NADA;
    return false;
  }
  if (f == F_CONFIRMADO) f = F_FORMATANDO;
  if (f != mostrado || !desenhado.length()) {
    if (f != mostrado) desde = millis();
    mostrado = f;
    desenhado = "formato";
    desenharFormato(f == F_PEDIDO);
  }
  if (f != F_PEDIDO) return true;
  if (millis() - pedidoEm > PRAZO_FORMATO_MS) {
    formato = F_CANCELADO;
  } else if (toque && millis() - desde > 1000 && x >= VOLTAR_X && x < VOLTAR_X + VOLTAR_L) {
    // Ignora o primeiro segundo, para um toque já em andamento não confirmar.
    if (y >= FORMATAR_Y && y < FORMATAR_Y + VOLTAR_A) formato = F_CONFIRMADO;
    else if (y >= VOLTAR_Y && y < VOLTAR_Y + VOLTAR_A) formato = F_CANCELADO;
  }
  return true;
}

}  // namespace

void arquivos_sd::abrir() {
  if (!cartao) cartao = xSemaphoreCreateMutex();
  prepararSenha();
  situacao = ABRINDO;
  formato = F_NADA;
  aberto = true;
  marca = MARCA_ABERTO;
  desenhado = "";
}

bool arquivos_sd::estavaAberto() {
  esp_reset_reason_t r = esp_reset_reason();
  bool sozinha = r == ESP_RST_SW || r == ESP_RST_PANIC || r == ESP_RST_INT_WDT ||
                 r == ESP_RST_TASK_WDT || r == ESP_RST_WDT;
  return sozinha && marca == MARCA_ABERTO;
}

void arquivos_sd::redesenhar() { desenhado = ""; }

bool arquivos_sd::atualizar(bool toque, int32_t x, int32_t y) {
  if (telaFormato(toque, x, y)) return true;
  if (toque && x >= VOLTAR_X && x < VOLTAR_X + VOLTAR_L && y >= VOLTAR_Y &&
      y < VOLTAR_Y + VOLTAR_A) {
    aberto = false;
    marca = 0;
    return false;
  }
  // Se a tarefa anterior ainda está desligando, tenta de novo na próxima volta.
  static uint32_t ultima = 0;
  if (millis() - ultima < 200 && desenhado.length()) return true;
  ultima = millis();
  if (!tarefaViva) {
    tarefaViva = true;
    if (xTaskCreatePinnedToCore(tarefa, "arquivos", 6144, nullptr, 1, nullptr, 1) != pdPASS) {
      tarefaViva = false;
      situacao = ERRO;
    }
  }
  Situacao s = situacao;
  String ip = sistema::estado().ip;
  String chave = String((int)s) + "|" + ip + "|" + tamanhoMB;
  if (chave != desenhado) {
    desenhado = chave;
    desenhar(s, ip);
  }
  return true;
}
