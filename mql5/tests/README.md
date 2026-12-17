# Testes do Headshot_EA

```bash
./mql5/tests/run_tests.sh      # -v mostra o log do robô
```

O script transforma `Headshot_EA.mq5` em C++ (tira `#property`, `#include <Trade\Trade.mqh>`
e a palavra `input`), compila com `g++` contra `mql5_shim.h` — um pedaço da API do MT5 com
mercado, símbolo, conta e corretora de mentira — e roda o robô tick a tick.

## O que isto prova

- **Sintaxe e tipos**: o arquivo compila com `-Wall -Wextra`. Pega erro de digitação,
  argumento trocado, variável não declarada.
- **Lógica**: 117 verificações sobre entrada, stop, alvo, breakeven no 1:1, saída na
  virada da linha, virada de mão, tamanho do lote, travas de reentrada e recusas da corretora.
- **Memória / comportamento indefinido**: passa limpo em `-fsanitize=address,undefined`.

## O que isto NÃO prova

- **Não é o MetaEditor.** MQL5 não é C++: o compilador da MetaQuotes pode reclamar de
  coisa que o `g++` aceita (conversão implícita, `string` vs `char`, ordem dos `input`).
  O arquivo ainda precisa compilar lá.
- **Não valida o indicador.** O `Headshot.ex5` aqui é falso: os buffers são preenchidos
  pelos testes. A ordem dos parâmetros no `iCustom` e o número dos buffers (0 = linha,
  2 = compra, 3 = venda) continuam sendo suposições a conferir no indicador de verdade.
- **Não é backtest.** Não há dado de mercado real, nem spread variável, nem slippage,
  nem custo. Os preços são escolhidos à mão para fechar conta exata.

## Arquivos

| Arquivo | Papel |
|---|---|
| `mql5_shim.h` | API do MT5 + mercado/corretora simulados |
| `test_headshot_ea.cpp` | os 27 cenários e as asserções |
| `run_tests.sh` | transforma, compila e roda |
