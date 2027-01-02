#pragma once
// CARTÃO: dados dos jogos no micro SD.
//   /jogos/<jogo>/...  cópia da pasta cartao/ do GitHub, atualizada pela placa
//   /salvos/<jogo>.txt recordes e placares, que nunca são apagados nem enviados
#include <stddef.h>
#include <stdint.h>

#include <string>

namespace cartao {

enum Situacao : uint8_t { PROCURANDO, AUSENTE, PRONTO, BAIXANDO };

void iniciar();
Situacao situacao();
uint32_t versaoDados();    // muda quando o cartão entra ou chegam dados novos
void buscarAgora();        // procura dados novos no GitHub
void pausar(bool sim);     // durante uma partida, não começa a baixar nada

// Arquivos pequenos, de uma vez só. Falso se não houver cartão ou arquivo.
bool ler(const char *caminho, std::string &texto, size_t maximo = 8192);
bool existe(const char *caminho);
// Grava em /salvos/<nome>.txt, sem estragar o anterior se faltar energia.
bool salvar(const char *nome, const std::string &texto);
bool lerSalvo(const char *nome, std::string &texto);

}  // namespace cartao
