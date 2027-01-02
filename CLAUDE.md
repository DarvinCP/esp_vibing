# Regras para alterar este projeto

Placa ESP32-2432S028: ESP32 clássico, 4 MB de flash, tela 320x240, toque resistivo.

1. Se a mudança couber em `config.json`, altere só ele (até 3500 bytes, `linhas`
   com até 4 itens de cerca de 37 caracteres).
2. Mudança de lógica: altere `firmware/src/app.cpp`, em uma branch, e abra um pull
   request. Espere a compilação passar. Só faça merge com a aprovação do usuário:
   o merge instala o firmware na placa.
3. Não altere `sistema.cpp`, `versao.py`, a tabela de partições nem o workflow sem
   pedido explícito. São eles que mantêm o acesso remoto.
4. Em `app::atualizar()`, não bloqueie: use `millis()`, não `delay()` longo.
5. Nunca grave senhas, tokens ou dados pessoais: o repositório é público.
6. Compilar não prova que funciona. Peça ao usuário para conferir a versão e a tela.
7. Dados de jogos (fases, figuras, sons, textos longos) ficam em `cartao/jogos/<jogo>/`, não
   no firmware. Leia-os com `cartao::ler()` e guarde recordes com `cartao::salvar()`. O jogo
   deve avisar na tela se o cartão ou um arquivo faltar, e nunca travar com um arquivo errado.

Pinos livres: IO22 e IO27 (bons para I2C) e IO35 (só entrada, sem pull-up).
Em uso: 2, 12-15, 21 (tela); 25, 32, 33, 36, 39 (toque); 5, 18, 19, 23 (SD);
4, 16, 17 (LED RGB); 26 (alto-falante); 34 (sensor de luz); 0 (BOOT).
