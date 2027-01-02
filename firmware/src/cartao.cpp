#include "cartao.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <esp_http_client.h>
#include <mbedtls/md.h>

#include <functional>

#include "cartao_util.h"
#include "sistema.h"

extern "C" esp_err_t esp_crt_bundle_attach(void *conf);

namespace cartao {
namespace {

using namespace cartao_util;

// Segundo SPI (VSPI); a tela usa o outro.
constexpr int SD_CLK = 18, SD_MISO = 19, SD_MOSI = 23, SD_CS = 5;
constexpr uint32_t EXAME_MS = 5000;               // confere se o cartão está lá
constexpr uint32_t PRIMEIRA_MS = 45 * 1000;       // depois da consulta do firmware
constexpr uint32_t INTERVALO_MS = 30 * 60 * 1000;
constexpr uint32_t REPETIR_MS = 3 * 60 * 1000;
constexpr size_t MAX_LISTA = 32 * 1024;           // dá para cerca de 100 arquivos
constexpr uint32_t MAX_ARQUIVO = 4 * 1024 * 1024;
constexpr const char *INDICE = "/jogos/_indice.txt", *NOVO = "/jogos/_novo.tmp";

const String LISTA = String("https://api.github.com/repos/") + FW_REPO +
                     "/git/trees/main:cartao?recursive=1";
const String BASE = String("https://raw.githubusercontent.com/") + FW_REPO + "/main/cartao/";

SemaphoreHandle_t trava = nullptr;  // montar, desmontar e trocar arquivos
volatile bool montado = false, examinado = false, baixando = false;
volatile bool pausado = false, pedido = false;
volatile uint32_t dados = 1;

struct Uso {
  bool ok;
  explicit Uso(uint32_t ms) { ok = trava && xSemaphoreTake(trava, pdMS_TO_TICKS(ms)) == pdTRUE; }
  ~Uso() {
    if (ok) xSemaphoreGive(trava);
  }
};

// Sem trava: quem chama já está com ela ou é a própria tarefa do cartão.
bool lerArquivo(const char *caminho, std::string &texto, size_t maximo) {
  texto.clear();
  if (!SD.exists(caminho)) return false;
  File f = SD.open(caminho);
  if (!f || f.isDirectory() || f.size() > maximo) return false;
  texto.resize(f.size());
  return texto.empty() || f.read((uint8_t *)&texto[0], texto.size()) == texto.size();
}

bool gravarArquivo(const char *caminho, const char *temporario, const std::string &texto) {
  File f = SD.open(temporario, FILE_WRITE);
  if (!f) return false;
  bool ok = f.write((const uint8_t *)texto.data(), texto.size()) == texto.size();
  f.close();
  if (ok && SD.exists(caminho)) SD.remove(caminho);
  return ok && SD.rename(temporario, caminho);
}

void examinar() {
  Uso uso(1000);
  if (!uso.ok) return;
  static uint8_t setor[512];
  if (montado && !SD.readRAW(setor, 0)) {  // foi retirado
    montado = false;
    SD.end();
    dados++;
  }
  if (!montado) {
    SD.end();
    montado = SD.begin(SD_CS, SPI, 16000000, "/sd", 5) || SD.begin(SD_CS, SPI, 4000000, "/sd", 5);
    if (montado) {
      SD.mkdir("/jogos");
      SD.mkdir("/salvos");
      dados++;
    }
  }
  examinado = true;
}

// --- Dados novos do GitHub ---

using Destino = std::function<bool(const uint8_t *, size_t)>;

bool baixar(const String &url, const Destino &destino) {
  esp_http_client_config_t cfg = {};
  cfg.url = url.c_str();
  cfg.timeout_ms = 15000;
  cfg.buffer_size = 4096;
  cfg.buffer_size_tx = 1024;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t http = esp_http_client_init(&cfg);
  if (!http) return false;
  bool ok = false;
  if (esp_http_client_open(http, 0) == ESP_OK && esp_http_client_fetch_headers(http) >= 0 &&
      esp_http_client_get_status_code(http) == 200) {
    static uint8_t buf[2048];  // usado só pela tarefa do cartão
    ok = true;
    for (;;) {
      int n = esp_http_client_read(http, (char *)buf, sizeof(buf));
      if (n < 0 || (n > 0 && !destino(buf, n))) ok = false;
      if (n <= 0 || !ok) break;
      vTaskDelay(1);
    }
    ok = ok && esp_http_client_is_complete_data_received(http);
  }
  esp_http_client_cleanup(http);
  return ok;
}

void criarPastas(const std::string &caminho) {
  for (size_t i = caminho.find('/', 1); i != std::string::npos; i = caminho.find('/', i + 1))
    if (!SD.exists(caminho.substr(0, i).c_str())) SD.mkdir(caminho.substr(0, i).c_str());
}

// O identificador do GitHub é o SHA-1 de "blob <tamanho>\0" seguido do conteúdo.
// O arquivo antigo só é trocado depois de conferir o novo inteiro.
bool baixarArquivo(const std::string &caminho, const std::string &sha, uint32_t tamanho) {
  if (tamanho > MAX_ARQUIVO) return false;
  File f = SD.open(NOVO, FILE_WRITE);
  if (!f) return false;
  mbedtls_md_context_t md;
  mbedtls_md_init(&md);
  mbedtls_md_setup(&md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA1), 0);
  mbedtls_md_starts(&md);
  char cab[24];
  int n = snprintf(cab, sizeof(cab), "blob %u", (unsigned)tamanho);
  mbedtls_md_update(&md, (const uint8_t *)cab, n + 1);
  uint32_t recebido = 0;
  bool ok = baixar(BASE + caminho.c_str(), [&](const uint8_t *d, size_t k) {
    recebido += k;
    mbedtls_md_update(&md, d, k);
    return recebido <= tamanho && f.write(d, k) == k;
  });
  f.close();
  uint8_t hash[20];
  mbedtls_md_finish(&md, hash);
  mbedtls_md_free(&md);
  char hex[41];
  for (int i = 0; i < 20; i++) snprintf(hex + 2 * i, 3, "%02x", hash[i]);
  if (!ok || recebido != tamanho || sha != hex) return false;

  std::string destino = "/" + caminho;
  Uso uso(2000);
  if (!uso.ok) return false;
  criarPastas(destino);
  if (SD.exists(destino.c_str())) SD.remove(destino.c_str());
  return SD.rename(NOVO, destino.c_str());
}

// Deixa /jogos igual à pasta cartao/jogos do repositório. Só apaga o que ela mesma
// baixou antes (está no índice) e saiu do GitHub. Falso: tentar de novo mais cedo.
bool sincronizar() {
  String texto;
  if (!baixar(LISTA, [&](const uint8_t *d, size_t n) {
        return texto.length() + n <= MAX_LISTA && texto.concat((const char *)d, n);
      }))
    return false;
  JsonDocument filtro, lista;
  filtro["truncated"] = true;
  filtro["tree"][0]["path"] = filtro["tree"][0]["type"] = true;
  filtro["tree"][0]["sha"] = filtro["tree"][0]["size"] = true;
  if (deserializeJson(lista, texto, DeserializationOption::Filter(filtro))) return false;
  texto = String();
  if ((lista["truncated"] | true) || !lista["tree"].is<JsonArray>()) return false;

  std::string antigo, novo;
  lerArquivo(INDICE, antigo, 16384);
  bool tudo = true, mudou = false;
  for (JsonObject i : lista["tree"].as<JsonArray>()) {
    std::string caminho = i["path"] | "", sha = i["sha"] | "";
    if (strcmp(i["type"] | "", "blob") || !caminhoValido(caminho) || sha.size() != 40) continue;
    std::string tinha = procurar(antigo, caminho);
    if (tinha != sha || !SD.exists(("/" + caminho).c_str())) {
      // O GitHub pode entregar a versão antiga por uns minutos: fica para a próxima.
      if (!montado || sistema::estado().atualizando ||
          !baixarArquivo(caminho, sha, i["size"] | 0)) {
        Serial.printf("[cartao] falhou: %s\n", caminho.c_str());
        tudo = false;
        if (tinha.size()) novo += tinha + " " + caminho + "\n";
        continue;
      }
      mudou = true;
    }
    novo += sha + " " + caminho + "\n";
  }
  {
    Uso uso(2000);
    if (!uso.ok) return false;
    size_t pos = 0;
    std::string sha, caminho;
    while (proximaLinha(antigo, pos, sha, caminho))
      if (procurar(novo, caminho).empty()) {
        SD.remove(("/" + caminho).c_str());
        mudou = true;
      }
    if (novo != antigo && !gravarArquivo(INDICE, NOVO, novo)) tudo = false;
  }
  if (mudou) dados++;
  return tudo;
}

void tarefa(void *) {
  SPI.begin(SD_CLK, SD_MISO, SD_MOSI, SD_CS);
  uint32_t exame = 0, proxima = PRIMEIRA_MS;
  for (;;) {
    if (!examinado || millis() - exame > EXAME_MS) {
      examinar();
      exame = millis();
    }
    sistema::Estado e = sistema::estado();
    bool hora = pedido || (int32_t)(millis() - proxima) >= 0;
    if (hora && montado && !pausado && e.wifi && !e.atualizando && strlen(FW_REPO)) {
      pedido = false;
      baixando = true;
      bool ok = sincronizar();
      baixando = false;
      proxima = millis() + (ok ? INTERVALO_MS : REPETIR_MS);
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

}  // namespace

void iniciar() {
  trava = xSemaphoreCreateMutex();
  // Apaga a senha guardada pelo antigo acesso ao cartão pelo navegador.
  Preferences p;
  if (p.begin("arquivos")) {
    if (p.isKey("senha")) p.clear();
    p.end();
  }
  // Núcleo 1: no 0, as contas do HTTPS somadas ao Wi-Fi poderiam disparar o watchdog.
  xTaskCreatePinnedToCore(tarefa, "cartao", 10240, nullptr, 1, nullptr, 1);
}

Situacao situacao() {
  if (!examinado) return PROCURANDO;
  if (!montado) return AUSENTE;
  return baixando ? BAIXANDO : PRONTO;
}

uint32_t versaoDados() { return dados; }
void buscarAgora() { pedido = true; }
void pausar(bool sim) { pausado = sim; }

bool ler(const char *caminho, std::string &texto, size_t maximo) {
  texto.clear();
  if (!montado) return false;
  Uso uso(500);
  return uso.ok && montado && lerArquivo(caminho, texto, maximo);
}

bool existe(const char *caminho) {
  if (!montado) return false;
  Uso uso(500);
  return uso.ok && montado && SD.exists(caminho);
}

bool salvar(const char *nome, const std::string &texto) {
  if (!montado) return false;
  Uso uso(500);
  std::string base = std::string("/salvos/") + nome;
  return uso.ok && montado &&
         gravarArquivo((base + ".txt").c_str(), (base + ".tmp").c_str(), texto);
}

bool lerSalvo(const char *nome, std::string &texto) {
  std::string base = std::string("/salvos/") + nome;
  // Se faltou energia no meio da troca, a cópia nova ficou com o outro nome.
  return ler((base + ".txt").c_str(), texto) || ler((base + ".tmp").c_str(), texto);
}

}  // namespace cartao
