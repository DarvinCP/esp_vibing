#pragma once
// Funções puras do cartão, sem nada do Arduino: dá para testar no PC.
#include <stdlib.h>
#include <string.h>

#include <string>

namespace cartao_util {

// Só arquivos dentro de jogos/, com nomes simples (sem espaço nem acento).
inline bool caminhoValido(const std::string &p) {
  if (p.size() < 7 || p.size() > 100 || p.compare(0, 6, "jogos/")) return false;
  size_t inicio = 0;
  for (;;) {
    size_t fim = p.find('/', inicio);
    std::string parte = p.substr(inicio, fim == std::string::npos ? fim : fim - inicio);
    if (parte.empty() || parte[0] == '.') return false;
    for (char c : parte)
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '.' || c == '_' || c == '-'))
        return false;
    if (fim == std::string::npos) return true;
    inicio = fim + 1;
  }
}

// O índice tem uma linha "identificador caminho" por arquivo baixado.
// Percorre as linhas; falso quando acabam.
inline bool proximaLinha(const std::string &t, size_t &pos, std::string &sha, std::string &caminho) {
  while (pos < t.size()) {
    size_t fim = t.find('\n', pos);
    if (fim == std::string::npos) fim = t.size();
    std::string l = t.substr(pos, fim - pos);
    pos = fim + 1;
    if (l.size() < 42 || l[40] != ' ') continue;
    sha = l.substr(0, 40);
    caminho = l.substr(41);
    if (caminhoValido(caminho)) return true;
  }
  return false;
}

// Identificador do arquivo no índice, ou vazio.
inline std::string procurar(const std::string &indice, const std::string &caminho) {
  size_t pos = 0;
  std::string s, c;
  while (proximaLinha(indice, pos, s, c))
    if (c == caminho) return s;
  return "";
}

// Lê "chave número" de um texto com uma por linha.
inline int numero(const std::string &t, const char *chave, int padrao) {
  size_t n = strlen(chave), pos = 0;
  while (pos < t.size()) {
    size_t fim = t.find('\n', pos);
    if (fim == std::string::npos) fim = t.size();
    if (fim - pos > n + 1 && !t.compare(pos, n, chave) && t[pos + n] == ' ')
      return atoi(t.substr(pos + n + 1, fim - pos - n - 1).c_str());
    pos = fim + 1;
  }
  return padrao;
}

}  // namespace cartao_util
