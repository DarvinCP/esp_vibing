#include "tela.h"

#include <Arduino.h>
#include <Preferences.h>

LGFX tela;

namespace {

constexpr int MOSI_ = 13, MISO_ = 12, SCLK_ = 14, DC_ = 2, CS_ = 15, BL_ = 21;
constexpr int PINO_BOOT = 0;
enum Painel : uint8_t { NENHUM = 0, ILI9341 = 1, ST7789 = 2 };
Painel atual = NENHUM;

// Lê um registrador do painel, pino a pino, antes de a biblioteca assumir o barramento.
uint32_t lerRegistro(uint8_t cmd) {
  digitalWrite(CS_, LOW);
  digitalWrite(DC_, LOW);
  for (int i = 7; i >= 0; i--) {
    digitalWrite(MOSI_, cmd >> i & 1);
    digitalWrite(SCLK_, HIGH);
    delayMicroseconds(1);
    digitalWrite(SCLK_, LOW);
    delayMicroseconds(1);
  }
  digitalWrite(DC_, HIGH);
  uint32_t v = 0;
  for (int i = 0; i < 25; i++) {  // 1 pulso de espera + 24 bits
    digitalWrite(SCLK_, HIGH);
    delayMicroseconds(1);
    v = v << 1 | (uint32_t)digitalRead(MISO_);
    digitalWrite(SCLK_, LOW);
    delayMicroseconds(1);
  }
  digitalWrite(CS_, HIGH);
  return v & 0xFFFFFF;
}

Painel detectar() {
  pinMode(MOSI_, OUTPUT);
  pinMode(SCLK_, OUTPUT);
  pinMode(DC_, OUTPUT);
  pinMode(CS_, OUTPUT);
  pinMode(MISO_, INPUT);
  digitalWrite(SCLK_, LOW);
  digitalWrite(CS_, HIGH);
  delay(10);
  uint32_t id = lerRegistro(0x04);
  uint32_t status = lerRegistro(0x09);
  Serial.printf("[tela] id=%06X status=%06X\n", (unsigned)id, (unsigned)status);
  // O ILI9341 tem identificação zero, mas responde ao pedido de status. Na dúvida,
  // ST7789: é o painel das placas com duas entradas USB.
  bool responde = status != 0 && status != 0xFFFFFF;
  return (id == 0 && responde) ? ILI9341 : ST7789;
}

}  // namespace

void LGFX::configurar(bool st7789) {
  {
    auto c = bus_.config();
    c.spi_host = HSPI_HOST;
    c.spi_mode = 0;
    c.freq_write = 40000000;
    c.freq_read = 16000000;
    c.spi_3wire = false;
    c.use_lock = true;
    c.dma_channel = SPI_DMA_CH_AUTO;
    c.pin_sclk = SCLK_;
    c.pin_mosi = MOSI_;
    c.pin_miso = MISO_;
    c.pin_dc = DC_;
    bus_.config(c);
  }
  {
    auto c = luz_.config();
    c.pin_bl = BL_;
    c.freq = 12000;
    c.pwm_channel = 7;
    luz_.config(c);
  }
  {
    auto c = toque_.config();
    c.x_min = 300;
    c.x_max = 3900;
    c.y_min = 3700;
    c.y_max = 200;
    c.pin_int = -1;
    c.bus_shared = false;
    c.spi_host = -1;  // por software: a tela e o cartão já usam os dois SPI
    c.pin_sclk = 25;
    c.pin_mosi = 32;
    c.pin_miso = 39;
    c.pin_cs = 33;
    c.offset_rotation = st7789 ? 2 : 0;
    toque_.config(c);
  }
  lgfx::Panel_LCD *p = &ili_;
  if (st7789) p = &st_;
  {
    auto c = p->config();
    c.pin_cs = CS_;
    c.pin_rst = -1;
    c.pin_busy = -1;
    c.panel_width = 240;
    c.panel_height = 320;
    c.bus_shared = false;
    c.offset_rotation = st7789 ? 0 : 2;
    p->config(c);
  }
  p->setBus(&bus_);
  p->setLight(&luz_);
  p->setTouch(&toque_);
  setPanel(p);
}

void iniciarTela() {
  Preferences p;
  p.begin("tela");
  atual = (Painel)p.getUChar("painel", NENHUM);  // escolha feita no botão
  p.end();
  Painel lido = detectar();
  if (atual != ILI9341 && atual != ST7789) atual = lido;
  Serial.printf("[tela] painel=%s\n", atual == ST7789 ? "ST7789" : "ILI9341");
  tela.configurar(atual == ST7789);
  bool ok = tela.init();
  tela.setRotation(1);
  tela.setBrightness(180);
  Serial.printf("[tela] init=%d %dx%d\n", ok, (int)tela.width(), (int)tela.height());
}

// Toque curto no BOOT (menos de 1 s): troca o tipo de painel e reinicia.
// Segurar por 3 s continua apagando o Wi-Fi salvo.
void verificarTrocaDePainel() {
  static uint32_t desde = 0;
  if (digitalRead(PINO_BOOT) == LOW) {
    if (!desde) desde = millis();
    return;
  }
  uint32_t duracao = desde ? millis() - desde : 0;
  desde = 0;
  if (duracao < 50 || duracao > 1000) return;
  Preferences p;
  p.begin("tela");
  p.putUChar("painel", atual == ST7789 ? ILI9341 : ST7789);
  p.end();
  Serial.println("[tela] trocando o painel");
  delay(100);
  ESP.restart();
}
