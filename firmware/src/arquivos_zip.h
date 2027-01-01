#pragma once
// Gera um .zip sem compressão, em fluxo: nada fica guardado no cartão e, na memória,
// só 4 bytes por arquivo. Sem nada do Arduino: dá para testar no PC.
#include <stdint.h>

#include <deque>
#include <functional>
#include <string>

namespace arquivos_zip {

constexpr uint32_t MAX_ITENS = 4000;
constexpr uint32_t DATA_VAZIA = 0x00210000;  // 01/01/1980

struct Item {
  std::string nome;  // caminho dentro do zip; pastas terminam em "/"
  bool pasta;
  uint32_t tamanho;
  uint32_t data;  // data e hora no formato do DOS
};

using Visita = std::function<bool(const Item &)>;
using Saida = std::function<bool(const char *, size_t)>;
// Chama a visita para cada item, sempre na mesma ordem. Falso: interrompido.
using Percorrer = std::function<bool(const Visita &)>;
// Entrega o conteúdo de um arquivo, em blocos.
using Conteudo = std::function<bool(const Item &, const Saida &)>;

struct Plano {
  uint32_t itens = 0, arquivos = 0;
  uint64_t conteudo = 0, total = 22;  // 22: registro final
};

inline uint32_t crc32(uint32_t c, const char *d, size_t n) {
  static const uint32_t T[16] = {0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC,
                                 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
                                 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
                                 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  c = ~c;
  while (n--) {
    c ^= (uint8_t)*d++;
    c = c >> 4 ^ T[c & 15];
    c = c >> 4 ^ T[c & 15];
  }
  return ~c;
}

inline void p16(std::string &s, uint32_t v) {
  s += (char)(v & 255);
  s += (char)(v >> 8 & 255);
}
inline void p32(std::string &s, uint32_t v) {
  p16(s, v & 0xFFFF);
  p16(s, v >> 16);
}

// Trecho comum ao cabeçalho de cada arquivo e ao índice do final.
inline void comum(std::string &s, const Item &i, uint32_t crc) {
  p16(s, 20);
  p16(s, i.pasta ? 0x0800 : 0x0808);  // nomes em UTF-8; CRC depois do conteúdo
  p16(s, 0);                          // sem compressão
  p32(s, i.data);
  p32(s, crc);
  p32(s, i.tamanho);
  p32(s, i.tamanho);
  p16(s, i.nome.size());
  p16(s, 0);
}

inline uint32_t tamanhoLocal(const Item &i) {
  return 30 + i.nome.size() + (i.pasta ? 0 : i.tamanho + 16);
}

inline bool planejar(const Percorrer &percorrer, Plano &p) {
  return percorrer([&](const Item &i) {
    p.itens++;
    if (!i.pasta) p.arquivos++;
    p.conteudo += i.tamanho;
    p.total += (uint64_t)30 + 46 + 2 * i.nome.size() + (i.pasta ? 0 : 16) + i.tamanho;
    return p.itens <= MAX_ITENS;
  });
}

inline bool gerar(const Percorrer &percorrer, const Conteudo &conteudo, const Saida &sai) {
  std::deque<uint32_t> crcs;
  std::string s;
  uint32_t indice = 0;
  bool ok = percorrer([&](const Item &i) {
    s.clear();
    p32(s, 0x04034b50);
    comum(s, i, 0);
    s += i.nome;
    if (!sai(s.data(), s.size())) return false;
    indice += tamanhoLocal(i);
    if (i.pasta) return true;
    uint32_t crc = 0, lido = 0;
    if (!conteudo(i, [&](const char *d, size_t n) {
          crc = crc32(crc, d, n);
          lido += n;
          return sai(d, n);
        }))
      return false;
    if (lido != i.tamanho) return false;
    crcs.push_back(crc);
    s.clear();
    p32(s, 0x08074b50);
    p32(s, crc);
    p32(s, i.tamanho);
    p32(s, i.tamanho);
    return sai(s.data(), s.size());
  });
  if (!ok) return false;

  // Índice: percorre de novo, em vez de guardar todos os nomes na memória.
  uint32_t posicao = 0, tamanhoIndice = 0, itens = 0;
  size_t n = 0;
  ok = percorrer([&](const Item &i) {
    if (!i.pasta && n >= crcs.size()) return false;
    s.clear();
    p32(s, 0x02014b50);
    p16(s, 20);
    comum(s, i, i.pasta ? 0 : crcs[n++]);
    p16(s, 0);
    p16(s, 0);
    p16(s, 0);
    p32(s, i.pasta ? 0x10 : 0);
    p32(s, posicao);
    s += i.nome;
    posicao += tamanhoLocal(i);
    tamanhoIndice += s.size();
    itens++;
    return sai(s.data(), s.size());
  });
  if (!ok || posicao != indice) return false;
  s.clear();
  p32(s, 0x06054b50);
  p32(s, 0);
  p16(s, itens);
  p16(s, itens);
  p32(s, tamanhoIndice);
  p32(s, indice);
  p16(s, 0);
  return sai(s.data(), s.size());
}

}  // namespace arquivos_zip
