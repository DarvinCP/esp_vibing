#pragma once
// Funções puras do gerenciador de arquivos, sem nada do Arduino: dá para testar no PC.
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include <string>

namespace arquivos_util {

inline int hexa(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

inline std::string decodificar(const char *s) {
  std::string r;
  while (*s) {
    if (*s == '%' && hexa(s[1]) >= 0 && hexa(s[2]) >= 0) {
      r += (char)(hexa(s[1]) * 16 + hexa(s[2]));
      s += 3;
    } else {
      r += *s == '+' ? ' ' : *s;
      s++;
    }
  }
  return r;
}

// Aceita só caminhos absolutos, sem "..", "//", barra no fim ou caracteres proibidos.
inline bool caminhoValido(const std::string &p) {
  if (p.empty() || p[0] != '/' || p.size() > 240) return false;
  if (p == "/") return true;
  size_t inicio = 1;
  for (;;) {
    size_t fim = p.find('/', inicio);
    std::string parte = p.substr(inicio, fim == std::string::npos ? fim : fim - inicio);
    if (parte.empty() || parte == "." || parte == "..") return false;
    for (unsigned char c : parte)
      if (c < 32 || c == 127 || strchr("\\:*?\"<>|", c)) return false;
    if (fim == std::string::npos) return true;
    inicio = fim + 1;
  }
}

inline std::string json(const char *s) {
  std::string r = "\"";
  for (; *s; s++) {
    unsigned char c = *s;
    if (c == '"' || c == '\\') {
      r += '\\';
      r += *s;
    } else if (c < 32) {
      char b[8];
      snprintf(b, sizeof(b), "\\u%04x", c);
      r += b;
    } else {
      r += *s;
    }
  }
  return r + "\"";
}

// Tipo para abrir no navegador. Nulo: só baixar. HTML e SVG ficam de fora de
// propósito, para um arquivo do cartão não rodar código na página.
inline const char *tipoVisivel(const std::string &p) {
  static const char *const T[][2] = {
      {".txt", "text/plain; charset=utf-8"}, {".csv", "text/plain; charset=utf-8"},
      {".log", "text/plain; charset=utf-8"}, {".json", "text/plain; charset=utf-8"},
      {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".png", "image/png"},
      {".gif", "image/gif"},  {".bmp", "image/bmp"},   {".pdf", "application/pdf"},
      {".mp3", "audio/mpeg"}, {".wav", "audio/wav"}};
  size_t ponto = p.rfind('.');
  if (ponto == std::string::npos) return nullptr;
  for (auto &t : T)
    if (!strcasecmp(p.c_str() + ponto, t[0])) return t[1];
  return nullptr;
}

}  // namespace arquivos_util
