# Dados dos jogos

A placa copia `jogos/` para o cartão SD. Este arquivo não é copiado.

- Um jogo por pasta: `jogos/<jogo>/`.
- Nomes só com letras sem acento, números, `.`, `_` e `-`. Arquivos com outros nomes são
  ignorados.
- Limites: cerca de 100 arquivos no total, até 4 MB cada um.
- Apagar um arquivo aqui apaga a cópia do cartão.

## Estufa Sombria (`jogos/estufa/`)

**Fases:** `fase1.txt`, `fase2.txt`... em sequência, até 50. Para criar uma fase, acrescente o
próximo número. São 16 linhas de 16 letras:

| Letra | O que é | Letra | O que é |
|---|---|---|---|
| `#` | parede de tijolo | `P` | início do jogador (só um) |
| `%` | parede de metal | `b` | besouro |
| `&` | parede de vidro | `f` | fungo, que atira esporos |
| `S` | saída | `+` | vida |
| `.` | chão | `e` | bateria |

As bordas precisam ser parede ou saída, e cabem até 28 pragas e itens por fase. Linhas que
começam com `;` são comentários.

**Figuras:** `figuras.txt` tem as seis figuras do jogo. Cada uma é o nome seguido de 16 linhas
de 8 letras: a metade esquerda do desenho. A direita é o espelho dela. As cores estão
explicadas no começo do arquivo.

Um arquivo com erro não trava a placa: o jogo mostra o nome dele na tela.
