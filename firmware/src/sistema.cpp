#include "sistema.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <esp_http_client.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>
#include <mbedtls/md.h>

#include <functional>

// Lista de certificados raiz do ESP-IDF. Declarada à mão porque o cabeçalho tem
// o mesmo nome de outro, da biblioteca WiFiClientSecure.
extern "C" esp_err_t esp_crt_bundle_attach(void *conf);

// Adia a confirmação do firmware novo: quem confirma é confirmarSeSaudavel().
extern "C" bool verifyRollbackLater() { return true; }

namespace sistema {
namespace {

constexpr uint32_t INTERVALO_MS = 5 * 60 * 1000;     // consulta ao GitHub
constexpr uint32_t REPETIR_MS = 15 * 1000;           // se a consulta falhar
constexpr uint64_t PRAZO_CONFIRMAR_US = 180ULL * 1000000;
constexpr uint32_t ESTAVEL_MS = 30 * 1000;
constexpr int MAX_TRAVAMENTOS = 3;
constexpr size_t MAX_CONFIG = 3500;
constexpr int PINO_BOOT = 0;

const String BASE_CONFIG =
    String("https://raw.githubusercontent.com/") + FW_REPO + "/main/config.json";
const String BASE_DIST =
    String("https://raw.githubusercontent.com/") + FW_REPO + "/dist/";
// O endereço acima pode entregar o manifesto antigo por uns 5 minutos (cache). A API
// do GitHub atrasa no máximo cerca de 1 minuto, mas aceita só 60 consultas por hora.
const String API_MANIFESTO = String("https://api.github.com/repos/") + FW_REPO +
                             "/contents/manifest.json?ref=dist";

SemaphoreHandle_t trava;
Estado est;
String configTexto;
uint32_t configVersao = 0;
Preferences prefs;
bool seguro = false;
volatile bool pendente = false;  // firmware novo ainda não confirmado
volatile bool pedido = false;
volatile uint32_t ultimoBatimento = 0;
esp_timer_handle_t prazo = nullptr;

template <typename F>
void comTrava(F f) {
  xSemaphoreTake(trava, portMAX_DELAY);
  f();
  xSemaphoreGive(trava);
}

void mensagem(const char *texto) {
  Serial.println(texto);
  comTrava([&] { strlcpy(est.mensagem, texto, sizeof(est.mensagem)); });
}

using Destino = std::function<bool(const uint8_t *, size_t)>;

// Baixa por HTTPS, validando o certificado do servidor.
bool baixar(const String &url, const Destino &destino) {
  esp_http_client_config_t cfg = {};
  cfg.url = url.c_str();
  cfg.timeout_ms = 15000;
  cfg.buffer_size = 4096;
  cfg.buffer_size_tx = 1024;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t http = esp_http_client_init(&cfg);
  if (!http) return false;
  // Faz a API devolver o arquivo em si; os outros endereços ignoram.
  esp_http_client_set_header(http, "Accept", "application/vnd.github.raw+json");

  bool ok = false;
  if (esp_http_client_open(http, 0) == ESP_OK &&
      esp_http_client_fetch_headers(http) >= 0 &&
      esp_http_client_get_status_code(http) == 200) {
    static uint8_t buf[4096];  // usado só pela tarefa de rede
    ok = true;
    for (;;) {
      int n = esp_http_client_read(http, (char *)buf, sizeof(buf));
      if (n < 0 || (n > 0 && !destino(buf, n))) ok = false;
      if (n <= 0 || !ok) break;
    }
    ok = ok && esp_http_client_is_complete_data_received(http);
  }
  esp_http_client_cleanup(http);
  return ok;
}

bool baixarTexto(const String &url, String &texto, size_t maximo) {
  texto = "";
  return baixar(url, [&](const uint8_t *d, size_t n) {
    return texto.length() + n <= maximo && texto.concat((const char *)d, n);
  });
}

void buscarConfig() {
  String novo;
  if (!baixarTexto(BASE_CONFIG, novo, MAX_CONFIG)) return;
  if (novo == configTexto) return;
  JsonDocument doc;
  if (deserializeJson(doc, novo)) {
    mensagem("config.json inválido");
    return;  // mantém a configuração anterior
  }
  comTrava([&] {
    configTexto = novo;
    configVersao++;
  });
  prefs.putBytes("config", novo.c_str(), novo.length());
}

bool instalar(int nova, const String &arquivo, const String &sha256, size_t tamanho) {
  const esp_partition_t *destino = esp_ota_get_next_update_partition(nullptr);
  if (!destino || tamanho == 0 || tamanho > destino->size) return false;
  esp_ota_handle_t ota;
  if (esp_ota_begin(destino, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK) return false;

  mbedtls_md_context_t md;
  mbedtls_md_init(&md);
  mbedtls_md_setup(&md, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 0);
  mbedtls_md_starts(&md);
  size_t recebido = 0;
  bool ok = baixar(BASE_DIST + arquivo, [&](const uint8_t *d, size_t n) {
    recebido += n;
    if (recebido > tamanho) return false;
    mbedtls_md_update(&md, d, n);
    comTrava([&] { est.progresso = recebido * 100 / tamanho; });
    return esp_ota_write(ota, d, n) == ESP_OK;
  });
  uint8_t hash[32];
  mbedtls_md_finish(&md, hash);
  mbedtls_md_free(&md);

  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", hash[i]);
  if (!ok || recebido != tamanho || !sha256.equalsIgnoreCase(hex)) {
    esp_ota_abort(ota);
    return false;
  }
  if (esp_ota_end(ota) != ESP_OK) return false;
  prefs.putInt("tentativa", nova);  // se voltarmos à versão antiga, esta falhou
  return esp_ota_set_boot_partition(destino) == ESP_OK;
}

// Retorna true se conseguiu consultar o GitHub.
bool verificarFirmware() {
  JsonDocument doc;
  auto consultar = [&](const String &url) {
    String texto;
    return baixarTexto(url, texto, 1024) && !deserializeJson(doc, texto) &&
           (doc["versao"] | 0) > 0;
  };
  if (!consultar(API_MANIFESTO) && !consultar(BASE_DIST + "manifest.json")) {
    mensagem("Sem resposta do GitHub");
    return false;
  }
  int nova = doc["versao"] | 0;
  if (pendente) return true;  // confirma primeiro; só depois atualiza de novo
  if (nova <= FW_VERSAO) {
    mensagem("Firmware em dia");
    return true;
  }
  if (nova == prefs.getInt("falhou", 0)) {
    char m[48];
    snprintf(m, sizeof(m), "v%d falhou; mantida a v%d", nova, FW_VERSAO);
    mensagem(m);
    return true;
  }
  mensagem("Baixando firmware novo");
  comTrava([] { est.progresso = 0; est.atualizando = true; });
  bool ok = instalar(nova, doc["arquivo"] | "", doc["sha256"] | "", doc["tamanho"] | 0);
  if (ok) {
    mensagem("Reiniciando");
    delay(500);
    ESP.restart();
  }
  comTrava([] { est.atualizando = false; });
  mensagem("Download falhou; tento depois");
  return true;
}

void prazoEsgotado(void *) {
  // O firmware novo não se provou em 3 minutos. Reiniciar sem confirmar faz o
  // bootloader voltar à versão anterior.
  if (pendente) esp_restart();
}

void confirmarSeSaudavel(bool github) {
  bool appVivo = ultimoBatimento != 0 && millis() - ultimoBatimento < 5000;
  if (!pendente || !github || !appVivo || millis() < ESTAVEL_MS) return;
  if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) return;
  pendente = false;
  esp_timer_stop(prazo);
  prefs.remove("tentativa");
  prefs.remove("falhou");
  mensagem("Firmware novo confirmado");
}

void conectarWifi() {
  WiFi.mode(WIFI_STA);
  WiFiManager wm;
  if (wm.getWiFiIsSaved()) {
    WiFi.setAutoReconnect(true);
    WiFi.begin();
    return;
  }
  // Primeira vez: a placa cria uma rede própria para você informar o Wi-Fi.
  char senha[12];
  snprintf(senha, sizeof(senha), "%08u", (unsigned)(esp_random() % 100000000));
  comTrava([&] {
    strlcpy(est.portalRede, "CYD-Config", sizeof(est.portalRede));
    strlcpy(est.portalSenha, senha, sizeof(est.portalSenha));
  });
  // Também pelo cabo, caso a tela não funcione.
  Serial.printf("\n>>> Rede: CYD-Config   Senha: %s\n\n", senha);
  while (!wm.startConfigPortal("CYD-Config", senha)) delay(1000);
  comTrava([] { est.portalRede[0] = est.portalSenha[0] = 0; });
  WiFi.setAutoReconnect(true);
}

// Segurar BOOT por 3 s apaga o Wi-Fi salvo e reabre a configuração.
void verificarBotaoBoot() {
  static uint32_t desde = 0;
  if (digitalRead(PINO_BOOT) == HIGH) {
    desde = 0;
  } else if (!desde) {
    desde = millis();
  } else if (millis() - desde > 3000) {
    WiFiManager wm;
    wm.resetSettings();
    ESP.restart();
  }
}

// Roda separada do loop(): mesmo que o app trave, o OTA continua funcionando.
void tarefaRede(void *) {
  conectarWifi();
  uint32_t ultima = 0, espera = 0;
  bool contadorZerado = false;
  for (;;) {
    bool on = WiFi.status() == WL_CONNECTED;
    comTrava([&] {
      est.wifi = on;
      strlcpy(est.ip, on ? WiFi.localIP().toString().c_str() : "", sizeof(est.ip));
    });
    verificarBotaoBoot();
    if (!contadorZerado && !seguro && millis() > 60000) {
      prefs.putInt("travou", 0);
      contadorZerado = true;
    }
    bool temRepo = strlen(FW_REPO) > 0;
    if (on && temRepo && (pedido || millis() - ultima >= espera)) {
      if (pedido) prefs.remove("falhou");  // pedido manual: tenta de novo
      pedido = false;
      buscarConfig();
      bool github = verificarFirmware();
      confirmarSeSaudavel(github);
      ultima = millis();
      espera = (github && !pendente) ? INTERVALO_MS : REPETIR_MS;
    }
    delay(100);
  }
}

}  // namespace

void iniciar() {
  trava = xSemaphoreCreateMutex();
  pinMode(PINO_BOOT, INPUT_PULLUP);
  prefs.begin("sistema");

  // A versão que tentamos instalar não é a que está rodando? Então ela falhou.
  int tentativa = prefs.getInt("tentativa", 0);
  if (tentativa && tentativa != FW_VERSAO) {
    prefs.putInt("falhou", tentativa);
    prefs.remove("tentativa");
  }

  esp_ota_img_states_t situacao;
  pendente = esp_ota_get_state_partition(esp_ota_get_running_partition(), &situacao) == ESP_OK &&
             situacao == ESP_OTA_IMG_PENDING_VERIFY;
  if (pendente) {
    esp_timer_create_args_t args = {};
    args.callback = prazoEsgotado;
    args.name = "prazo";
    esp_timer_create(&args, &prazo);
    esp_timer_start_once(prazo, PRAZO_CONFIRMAR_US);
  }

  esp_reset_reason_t r = esp_reset_reason();
  bool travou = r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT ||
                r == ESP_RST_WDT;
  int travamentos = travou ? prefs.getInt("travou", 0) + 1 : 0;
  prefs.putInt("travou", travamentos);
  seguro = travamentos >= MAX_TRAVAMENTOS;

  size_t n = prefs.getBytesLength("config");
  if (n > 0 && n <= MAX_CONFIG) {
    std::unique_ptr<char[]> b(new char[n]);
    prefs.getBytes("config", b.get(), n);
    configTexto.concat(b.get(), n);
    configVersao = 1;
  }

  xTaskCreatePinnedToCore(tarefaRede, "rede", 12288, nullptr, 1, nullptr, 0);
}

void batimento() { ultimoBatimento = millis(); }
bool modoSeguro() { return seguro; }
int versao() { return FW_VERSAO; }
void verificarAgora() {
  mensagem(estado().wifi ? "Verificando..." : "Sem Wi-Fi; verifico ao conectar");
  pedido = true;
}

Estado estado() {
  Estado copia;
  comTrava([&] { copia = est; });
  return copia;
}

uint32_t versaoConfig() {
  uint32_t v;
  comTrava([&] { v = configVersao; });
  return v;
}

bool lerConfig(JsonDocument &doc) {
  String texto;
  comTrava([&] { texto = configTexto; });
  return texto.length() && !deserializeJson(doc, texto);
}

}  // namespace sistema
