# CYD remoto

Firmware para a ESP32-2432S028 que se atualiza sozinho a partir deste repositório.

| O que mudar | Onde | Como chega à placa |
|---|---|---|
| Textos, brilho, limite do alerta | `config.json` | Direto, sem recompilar |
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

## Arquivos do cartão SD

Toque em **Arquivos** na tela e abra no navegador, na mesma rede Wi-Fi, o endereço
mostrado. Entre com o usuário e a senha da tela (a senha é sorteada uma vez e
fica guardada só na placa). Dá para baixar, enviar e apagar arquivos, criar pastas e
baixar uma pasta inteira em .zip (até 4000 itens e 4 GB). Também dá para formatar o cartão
(FAT32, blocos de 32 KB, alinhado): a página pede e um toque na tela da placa confirma. O cartão
precisa estar em FAT32. O acesso usa HTTP, sem criptografia, e desliga ao sair da tela.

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
