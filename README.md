# CYD remoto

Firmware para a ESP32-2432S028 que se atualiza sozinho a partir deste repositório.

| O que mudar | Onde | Como chega à placa |
|---|---|---|
| Textos, brilho, limite do alerta | `config.json` | Direto, sem recompilar |
| Fases e figuras dos jogos | `cartao/jogos/` | A placa copia para o cartão SD |
| Tela, sensores, verificações | `firmware/src/app.cpp` | O GitHub compila e a placa instala |

A placa consulta o GitHub a cada 5 minutos. O GitHub pode levar mais alguns
minutos para entregar o arquivo novo, por causa do cache.

## Primeira instalação

1. Crie um repositório **público** no GitHub, com a branch `main`, e envie estes
   arquivos, incluindo a pasta oculta `.github`.
2. Na aba **Actions**, espere a execução "firmware" ficar verde.
3. Na branch `dist`, baixe `primeira-gravacao.bin`.
4. Conecte a placa por USB e abra <https://espressif.github.io/esptool-js/> no
   Chrome ou Edge. Conecte e grave o arquivo no endereço `0x0`.
   Isso apaga o que havia na placa.
5. Siga as instruções da tela para informar o Wi-Fi (somente redes de 2,4 GHz).

Depois disso, o cabo só é necessário para alimentar a placa.

## Dados dos jogos no cartão SD

O código dos jogos fica no firmware. Fases, figuras e outros dados ficam no cartão
micro SD (FAT32), e a origem deles é a pasta `cartao/` deste repositório:

| No GitHub | No cartão | O que é |
|---|---|---|
| `cartao/jogos/<jogo>/` | `/jogos/<jogo>/` | Dados do jogo. A placa copia pelo Wi-Fi |
| (não existe) | `/salvos/<jogo>.txt` | Recordes e placares. Só existem no cartão |

A placa procura dados novos 45 segundos depois de ligar, a cada 30 minutos e ao tocar
em **Verificar**. Não é preciso recompilar. O formato está em `cartao/LEIA-ME.md`.

## Proteções

- **Rollback:** um firmware novo precisa manter o app rodando, conectar ao Wi-Fi
  e acessar o GitHub em até 3 minutos. Senão, a placa volta ao anterior e não
  tenta a mesma versão de novo.
- **Modo seguro:** após 3 travamentos seguidos, a placa roda só o Wi-Fi e o OTA,
  à espera de uma correção.
- **Integridade:** o download usa HTTPS com certificado validado e SHA-256.
  O firmware não é assinado: quem puder alterar o repositório controla a placa.
  Ative a verificação em duas etapas no GitHub.

Se a tela ficar apagada, branca ou espelhada, dê um toque curto no botão BOOT: a
placa troca o tipo de painel e reinicia. A senha da rede `CYD-Config` também sai
pelo cabo (115200 baud).

Para trocar de Wi-Fi, segure o botão BOOT por 3 segundos com a placa ligada.
Nunca coloque senhas neste repositório.
