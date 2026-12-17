//+------------------------------------------------------------------+
//|                                                 Headshot_EA.mq5  |
//|   Robô que executa os sinais do indicador Headshot exatamente    |
//|   como ele desenha, sem nenhum filtro extra:                     |
//|     - entra no instante em que a seta aparece;                   |
//|     - usa a mesma entrada, o mesmo stop e o mesmo alvo;          |
//|     - move o stop para a entrada no Alvo 1 (1:1);                |
//|     - fecha quando a linha vira contra;                          |
//|     - vira a mão quando o sinal contrário aparece.               |
//|   Requer Headshot.ex5 na pasta MQL5\Indicators.                  |
//+------------------------------------------------------------------+
#property copyright   "Headshot"
#property version     "2.00"
#property description "HEADSHOT EA - opera os sinais do indicador Headshot, sem filtros extras."
#property tester_indicator "Headshot.ex5"

#include <Trade\Trade.mqh>

//--- buffers do indicador
#define HS_BUF_LINHA   0
#define HS_BUF_COMPRA  2
#define HS_BUF_VENDA   3

//--- resultado da tentativa de entrada
#define HS_EXECUTADO   1
#define HS_IGNORADO    0
#define HS_TENTAR_DNV -1

//--- mesmos enums do indicador (a ordem dos valores precisa bater)
enum ENUM_HS_MODO
  {
   HS_AUTO   = 0, // Automático pelo timeframe (recomendado)
   HS_CUSTOM = 1  // Personalizado
  };

enum ENUM_HS_PERFIL
  {
   HS_CONSERVADOR = 0, // Conservador (menos sinais, mais filtrados)
   HS_EQUILIBRADO = 1, // Equilibrado (recomendado)
   HS_AGRESSIVO   = 2  // Agressivo (mais sinais, pega viradas cedo)
  };

//--- entradas
input group "=== INDICADOR (mesmos parâmetros do Headshot) ==="
input bool            InpModoSimples     = true;             // MODO SIMPLES: entra no sinal, usa o stop e o Alvo 1 do indicador, e nada mais
input string          InpNomeIndicador   = "Headshot";       // Nome do indicador na pasta Indicators
input bool            InpPadroesDoIndicador = true;        // Usar os padrões do próprio indicador (ignora os parâmetros abaixo)
input ENUM_HS_MODO    InpModo            = HS_AUTO;          // Modo de operação
input ENUM_HS_PERFIL  InpPerfil          = HS_EQUILIBRADO;   // Perfil dos sinais
input int             InpAtrPeriodo      = 10;               // Período do ATR (Personalizado)
input double          InpAtrMult         = 2.0;              // Multiplicador do ATR (Personalizado)
input int             InpEmaPeriodo      = 50;               // EMA de tendência (Personalizado)
input double          InpAdxMin          = 20.0;             // ADX mínimo (Personalizado)
input int             InpIntervalo       = 5;                // Candles mínimos entre sinais (Personalizado)
input bool            InpFiltroTendencia = true;             // Só a favor da tendência (EMA)
input bool            InpFiltroForca     = true;             // Ignorar mercado lateral (ADX)
input int             InpAdxPeriodo      = 14;               // Período do ADX
input bool            InpFiltroTempoMaior= true;             // Confirmar com o tempo maior
input ENUM_TIMEFRAMES InpTempoMaior      = PERIOD_CURRENT;   // Tempo maior (Atual = automático)
input int             InpEmaTempoMaior   = 50;               // EMA do tempo maior
input double          InpRR              = 1.0;              // Alvo (vezes o stop) | 1.0 = Alvo 1 do indicador, 2.0 = alvo final
input int             InpBarrasHistorico = 5000;             // Candles de histórico do indicador

input group "=== EXECUÇÃO ==="
input bool            InpEntrarNoPrecoDoSinal = true;        // Entrar no preço que o indicador pede (espera o preço voltar)
input int             InpCandlesEspera        = 3;           // Candles de espera por esse preço antes de desistir
input bool            InpEntradaInstantanea = true;          // Entrar no instante em que a seta aparece (false = esperar o candle fechar)
input bool            InpBreakeven          = false;         // Subir o stop para a entrada no Alvo 1 (1:1) | desligado = só o stop e o alvo do indicador
input bool            InpSairNaVirada       = false;         // Fechar quando a linha virar contra (o indicador NÃO tem essa regra)
input bool            InpDiagnostico        = true;          // Relatar no log o que o indicador está devolvendo

input group "=== BUFFERS DO INDICADOR ==="
input bool            InpBufferAuto  = true;                 // Descobrir sozinho quais buffers são a linha e as setas
input int             InpBufLinha    = 0;                    // Buffer da linha (só se Auto estiver desligado)
input int             InpBufCompra   = 2;                    // Buffer das setas de compra
input int             InpBufVenda    = 3;                    // Buffer das setas de venda

input group "=== TAMANHO DA POSIÇÃO ==="
input double          InpLoteFixo        = 1.0;              // Lote fixo em toda entrada (0 = calcular pelo risco abaixo)
input double          InpRiscoPct        = 0.0;              // Risco por operação (% do saldo) | só vale com lote fixo = 0
input double          InpMargemMaxPct    = 20.0;             // Máximo da margem livre numa operação (%) | 0 = sem trava
input double          InpLoteMax         = 0.0;              // Teto de lote (0 = só o limite da corretora)

input group "=== GERAL ==="
input ulong           InpMagic           = 20261112;         // Número mágico
input int             InpDesvio          = 30;               // Desvio máximo na execução (pontos)

//--- globais
CTrade   trade;
int      hHS  = INVALID_HANDLE;
int      hAtr = INVALID_HANDLE;
double   gRR  = 2.0;
//--- sinal esperando o preço que o indicador pede
int      gEspDir     = 0;          // 0 = nada esperando
double   gEspEntrada = 0.0, gEspStop = 0.0, gEspAlvo = 0.0;
datetime gEspBarra   = 0;          // candle em que o sinal nasceu
int      gEspCandles = 0;          // candles ja esperados
datetime gEspUltima  = 0;          // ultimo candle contado
int      gEspEntrou  = 0, gEspVenceu = 0;   // para o resumo

bool     gBreakeven     = false;   // valem estes, não os inputs: o modo
bool     gSairNaVirada  = false;   // simples manda neles
int      gIdx = 0;                 // candle que o robô lê: 0 = ao vivo, 1 = fechado
datetime gBarraOperada = 0;        // candle cujo sinal já foi tratado
bool     gIniciando    = true;     // ignora um sinal que já estava no gráfico ao ligar
datetime gBarraTentativa = 0;      // candle das tentativas de envio abaixo
int      gTentativas     = 0;      // quantas vezes a corretora já recusou esse sinal

bool     gAvisouLeitura    = false; // já avisou que não consegue ler os buffers
bool     gAvisouMargem     = false; // já avisou que a corretora não informa margem
bool     gAvisouOnde      = false; // já disse em que candle o indicador marca
int      gBufLinha  = HS_BUF_LINHA; // buffers em uso (podem ser descobertos)
int      gBufCompra = HS_BUF_COMPRA;
int      gBufVenda  = HS_BUF_VENDA;
bool     gBuffersOk     = false;   // já descobriu os buffers
datetime gTentouDetectar = 0;      // última barra em que tentou descobrir
int      gTentativasBuf  = 0;      // quantas vezes tentou descobrir
bool     gAvisouBuffers  = false;  // já desistiu de descobrir sozinho

#define HS_MAX_DETECCOES 50        // depois disso avisa que não conseguiu
bool     gDiagInicio      = false; // diagnóstico do primeiro tick
bool     gDiagLeitura     = false; // diagnóstico da primeira leitura boa
int      gSinaisVistos    = 0;     // contadores do resumo final
int      gEntradas        = 0;
int      gFechouVirada    = 0;     // posições fechadas pela virada da linha
int      gFechouContrario = 0;     // posições fechadas por sinal contrário
int      gBreakevens      = 0;     // vezes que o stop subiu para a entrada
int      gCortesMargem    = 0;     // entradas com lote cortado pela margem
double   gDiagBuf[5000];           // área de leitura do diagnóstico

#define HS_MAX_TENTATIVAS 5        // depois disso o robô desiste do sinal
#define HS_DIAG_BUFFERS   8        // quantos buffers do indicador o diagnóstico varre

//+------------------------------------------------------------------+
//| Mesmo período de ATR que o indicador usa                         |
//+------------------------------------------------------------------+
int AtrPeriodoUsado()
  {
   if(!InpPadroesDoIndicador && InpModo == HS_CUSTOM)
      return (int)MathMax(1, InpAtrPeriodo);
   int s = PeriodSeconds(_Period);
   if(s <= 300)  return 10;
   if(s <= 3600) return 14;
   return 21;
  }

//+------------------------------------------------------------------+
int OnInit()
  {
   if(!InpModoSimples && InpRR <= 0.0)
     {
      Print("Headshot EA: o alvo (vezes o stop) precisa ser maior que zero.");
      return INIT_PARAMETERS_INCORRECT;
     }
   if(InpMagic == 0)
     {
      Print("Headshot EA: o número mágico não pode ser 0. Com 0 o robô trataria ",
            "as operações abertas na mão como se fossem dele, e fecharia elas.");
      return INIT_PARAMETERS_INCORRECT;
     }
   if(InpDesvio < 0)
     {
      Print("Headshot EA: o desvio máximo não pode ser negativo (viraria ",
            "slippage sem limite nenhum).");
      return INIT_PARAMETERS_INCORRECT;
     }
   if(InpMargemMaxPct < 0.0 || InpMargemMaxPct > 100.0)
     {
      Print("Headshot EA: a trava de margem tem de ficar entre 0 e 100%. ",
            "0 desliga a trava, 20 é um valor sensato.");
      return INIT_PARAMETERS_INCORRECT;
     }
   if(InpLoteMax < 0.0)
     {
      Print("Headshot EA: o teto de lote não pode ser negativo (0 = sem teto).");
      return INIT_PARAMETERS_INCORRECT;
     }
   if(InpLoteFixo <= 0.0 && InpRiscoPct <= 0.0)
     {
      Print("Headshot EA: defina o risco por operação (%) ou um lote fixo. ",
            "Do jeito que está, nenhuma entrada teria tamanho.");
      return INIT_PARAMETERS_INCORRECT;
     }
   //--- O modo simples manda. Um input novo nasce com o padrão do robô, e
   //--- nao com o que ficou guardado na aba Inputs de testes anteriores.
   gRR           = InpModoSimples ? 1.0   : InpRR;
   gBreakeven    = InpModoSimples ? false : InpBreakeven;
   gSairNaVirada = InpModoSimples ? false : InpSairNaVirada;
   gIdx = (InpEntradaInstantanea ? 0 : 1);
   gBarraOperada   = 0;
   gIniciando      = true;
   gBarraTentativa = 0;
   gTentativas     = 0;
   gAvisouLeitura    = false;
   gAvisouMargem     = false;
   gAvisouOnde       = false;
   gDiagInicio       = false;
   gDiagLeitura      = false;
   gBufLinha       = InpBufLinha;
   gBufCompra      = InpBufCompra;
   gBufVenda       = InpBufVenda;
   gBuffersOk      = false;
   gTentouDetectar = 0;
   gTentativasBuf  = 0;
   gAvisouBuffers  = false;
   gSinaisVistos     = 0;
   gEntradas         = 0;
   gEspDir = 0; gEspEntrada = gEspStop = gEspAlvo = 0.0;
   gEspBarra = gEspUltima = 0; gEspCandles = 0;
   gEspEntrou = gEspVenceu = 0;
   gFechouVirada     = 0;
   gFechouContrario  = 0;
   gBreakevens       = 0;
   gCortesMargem     = 0;

   //--- Passar a lista de parâmetros só funciona se a ORDEM bater exatamente
   //--- com a lista de inputs do Headshot. Se não bater, o indicador roda com
   //--- os valores nos lugares errados e os sinais saem errados ou não saem.
   //--- Com InpPadroesDoIndicador o robô não passa nada e o indicador usa os
   //--- próprios padrões, que é o que ele desenha no gráfico.
   if(InpPadroesDoIndicador)
      hHS = iCustom(_Symbol, _Period, InpNomeIndicador);
   else
      hHS = iCustom(_Symbol, _Period, InpNomeIndicador,
                 InpModo, InpPerfil,
                 InpAtrPeriodo, InpAtrMult, InpEmaPeriodo, InpAdxMin, InpIntervalo,
                 InpFiltroTendencia, InpFiltroForca, InpAdxPeriodo,
                 InpFiltroTempoMaior, InpTempoMaior, InpEmaTempoMaior,
                 false,               // desenhar níveis (desligado no robô)
                 true,                // só último sinal
                 gRR,
                 15,                  // largura da caixa
                 true,                // linha
                 false,               // painel
                 (color)clrLimeGreen, (color)clrRed,
                 3,                   // tamanho da seta
                 InpBarrasHistorico,
                 false, false, false  // alertas desligados
                );
   if(hHS == INVALID_HANDLE)
     {
      Print("Headshot EA: não achei o indicador '", InpNomeIndicador,
            "'. Coloque o Headshot.ex5 em MQL5\\Indicators.");
      return INIT_FAILED;
     }

   hAtr = iATR(_Symbol, _Period, AtrPeriodoUsado());
   if(hAtr == INVALID_HANDLE)
     {
      Print("Headshot EA: erro ao criar o ATR.");
      return INIT_FAILED;
     }

   trade.SetExpertMagicNumber(InpMagic);
   trade.SetDeviationInPoints(InpDesvio);
   trade.SetTypeFillingBySymbol(_Symbol);

   Print("Headshot EA: indicador rodando com ",
         (InpPadroesDoIndicador ? "os padrões dele (nenhum parâmetro passado)."
                                : "os parâmetros do robô (a ordem precisa bater!)."));
   Print("Headshot EA ligado. Entrada ",
         (InpEntradaInstantanea ? "assim que a seta aparecer (candle ao vivo, senão o fechado)."
                                : "só com a seta no candle fechado."));
   //--- Retrato da conta. No backtest de US30 o teste acabou em "stop out"
   //--- com margin level de 1082%, usando 9% da margem: isso nao e falta de
   //--- margem. Estes numeros dizem com que regras a conta trabalha.
   double soCall = AccountInfoDouble(ACCOUNT_MARGIN_SO_CALL);
   double soSo   = AccountInfoDouble(ACCOUNT_MARGIN_SO_SO);
   bool   emPct  = (AccountInfoInteger(ACCOUNT_MARGIN_SO_MODE) == ACCOUNT_STOPOUT_MODE_PERCENT);
   Print("Headshot EA: CONTA -> alavancagem 1:", AccountInfoInteger(ACCOUNT_LEVERAGE),
         " | margin call ", DoubleToString(soCall, 2), (emPct ? "%" : " em dinheiro"),
         " | stop out ", DoubleToString(soSo, 2), (emPct ? "%" : " em dinheiro"), ".");
   Print("Headshot EA: SÍMBOLO -> margem inicial ",
         DoubleToString(SymbolInfoDouble(_Symbol, SYMBOL_MARGIN_INITIAL), 2),
         " | modo de cálculo ", SymbolInfoInteger(_Symbol, SYMBOL_TRADE_CALC_MODE),
         " | stops level ", SymbolInfoInteger(_Symbol, SYMBOL_TRADE_STOPS_LEVEL), ".");
   Print("Headshot EA: se o stop out da conta estiver acima do margin level ",
         "normal das operações, nenhuma trava de margem evita o encerramento.");

   string tamanho = (InpLoteFixo > 0.0)
      ? "LOTE FIXO de " + DoubleToString(InpLoteFixo, 2) + " em toda entrada"
      : "risco de " + DoubleToString(InpRiscoPct, 2) + "% do saldo (lote varia)";
   if(InpModoSimples)
      Print("Headshot EA: ***** MODO SIMPLES LIGADO ***** entra no sinal, ",
            "sai no stop ou no Alvo 1 do indicador. Breakeven, saída na virada ",
            "e o alvo 2:1 ficam ignorados, mesmo se estiverem marcados acima.");
   Print("Headshot EA: TAMANHO -> ", tamanho, ".");
   Print("Headshot EA: ALVO -> ", DoubleToString(gRR, 2), "x o stop",
         (gRR == 1.0 ? " (Alvo 1 do indicador, o primeiro)" : ""), ".");
   if(gBreakeven && gRR <= 1.0)
      Print("Headshot EA: com o alvo no 1:1 o breakeven não serve para nada - ",
            "ele subiria o stop no mesmo ponto em que a operação já fecha no alvo.");
   Print("Headshot EA: breakeven no 1:1 ", (gBreakeven ? "LIGADO" : "desligado"),
         " | saída na virada da linha ", (gSairNaVirada ? "LIGADA" : "desligada"),
         " | trava de margem ", (InpMargemMaxPct > 0.0
            ? DoubleToString(InpMargemMaxPct, 0) + "% da livre" : "desligada"), ".");
   return INIT_SUCCEEDED;
  }

//+------------------------------------------------------------------+
void OnDeinit(const int reason)
  {
   Print("Headshot EA: ===== RESUMO =====");
   Print("Headshot EA: sinais vistos ", gSinaisVistos, " | entradas ", gEntradas,
         " | lotes cortados pela margem ", gCortesMargem, ".");
   Print("Headshot EA: breakevens acionados ", gBreakevens,
         " | fechadas na virada da linha ", gFechouVirada,
         " | fechadas por sinal contrário ", gFechouContrario, ".");
   Print("Headshot EA: esperas atendidas no preço do indicador ", gEspEntrou,
         " | esperas vencidas sem entrar ", gEspVenceu, ".");
   Print("Headshot EA: as demais saíram no stop ou no alvo do indicador.");
   Print("Headshot EA: tamanho usado -> ", (InpLoteFixo > 0.0
            ? "lote fixo de " + DoubleToString(InpLoteFixo, 2)
            : "risco de " + DoubleToString(InpRiscoPct, 2) + "% do saldo"), ".");
   Print("Headshot EA: configuração -> breakeven ", (gBreakeven ? "LIGADO" : "desligado"),
         ", saída na virada ", (gSairNaVirada ? "LIGADA" : "desligada"),
         ", margem ", DoubleToString(InpMargemMaxPct, 0), "%.");
   if(hHS  != INVALID_HANDLE) IndicatorRelease(hHS);
   if(hAtr != INVALID_HANDLE) IndicatorRelease(hAtr);
  }

//+------------------------------------------------------------------+
//| Distância mínima para ENVIAR a ordem: só o stops level.          |
//| O freeze level não vale aqui, senão uma entrada boa seria        |
//| recusada à toa.                                                  |
//+------------------------------------------------------------------+
double DistanciaMinimaOrdem()
  {
   return (double)SymbolInfoInteger(_Symbol, SYMBOL_TRADE_STOPS_LEVEL) * _Point;
  }

//+------------------------------------------------------------------+
//| Distância mínima para MEXER numa posição aberta: aí o freeze      |
//| level conta, porque é ele que trava a modificação perto do preço. |
//+------------------------------------------------------------------+
double DistanciaMinimaAjuste()
  {
   double stops  = (double)SymbolInfoInteger(_Symbol, SYMBOL_TRADE_STOPS_LEVEL);
   double freeze = (double)SymbolInfoInteger(_Symbol, SYMBOL_TRADE_FREEZE_LEVEL);
   return MathMax(stops, freeze) * _Point;
  }

//+------------------------------------------------------------------+
bool EhMinha()
  {
   return PositionGetString(POSITION_SYMBOL) == _Symbol &&
          (ulong)PositionGetInteger(POSITION_MAGIC) == InpMagic;
  }

//+------------------------------------------------------------------+
//| Já existe posição aberta nessa direção?                          |
//+------------------------------------------------------------------+
bool PosicaoNaDirecao(const int dir)
  {
   for(int i = PositionsTotal() - 1; i >= 0; i--)
     {
      ulong t = PositionGetTicket(i);
      if(t == 0 || !EhMinha())
         continue;
      long tipo = PositionGetInteger(POSITION_TYPE);
      if((dir ==  1 && tipo == POSITION_TYPE_BUY) ||
         (dir == -1 && tipo == POSITION_TYPE_SELL))
         return true;
     }
   return false;
  }

//+------------------------------------------------------------------+
//| Fecha o que estiver contra a direção informada                   |
//+------------------------------------------------------------------+
void FecharContra(const int dir, const string motivo)
  {
   for(int i = PositionsTotal() - 1; i >= 0; i--)
     {
      ulong t = PositionGetTicket(i);
      if(t == 0 || !EhMinha())
         continue;
      long tipo = PositionGetInteger(POSITION_TYPE);
      bool contra = (dir ==  1 && tipo == POSITION_TYPE_SELL) ||
                    (dir == -1 && tipo == POSITION_TYPE_BUY);
      if(!contra)
         continue;
      if(trade.PositionClose(t))
        {
         if(StringFind(motivo, "linha") >= 0) gFechouVirada++;
         else                                 gFechouContrario++;
         Print("Headshot EA: posição ", t, " fechada (", motivo, ").");
        }
      else
         Print("Headshot EA: não consegui fechar a posição ", t, " (", motivo,
               "). Código ", trade.ResultRetcode(), " - ", trade.ResultRetcodeDescription());
     }
  }

//+------------------------------------------------------------------+
//| Breakeven no Alvo 1 (1:1), igual ao texto do indicador            |
//| Entrada do sinal recuperada de SL e TP: e = (TP + RR*SL)/(1+RR)   |
//+------------------------------------------------------------------+
void GerenciarBreakeven()
  {
   double minDist = DistanciaMinimaAjuste();

   for(int i = PositionsTotal() - 1; i >= 0; i--)
     {
      ulong t = PositionGetTicket(i);
      if(t == 0 || !EhMinha())
         continue;

      double abertura = PositionGetDouble(POSITION_PRICE_OPEN);
      double sl       = PositionGetDouble(POSITION_SL);
      double tp       = PositionGetDouble(POSITION_TP);
      long   tipo     = PositionGetInteger(POSITION_TYPE);
      if(sl == 0 || tp == 0)
         continue;

      //--- entrada do sinal, recuperada de SL e TP
      double e     = (tp + gRR * sl) / (1.0 + gRR);
      double risco = MathAbs(e - sl);
      //--- se ela não bate com o preenchimento real, o RR foi trocado com a
      //--- posição aberta ou o alvo foi mexido na mão: aí vale o que de fato
      //--- foi executado, senão o breakeven dispara na hora errada
      if(risco <= 0.0 || MathAbs(e - abertura) > 0.5 * risco)
         e = abertura;
      double a1   = 2.0 * e - sl;
      double novo = NormalizeDouble(abertura, _Digits);

      if(tipo == POSITION_TYPE_BUY)
        {
         if(sl >= abertura)
            continue; // já protegido
         double bid = SymbolInfoDouble(_Symbol, SYMBOL_BID);
         if(bid >= a1 && bid - novo >= minDist)
           {
            if(trade.PositionModify(t, novo, tp))
              { gBreakevens++;
                Print("Headshot EA: Alvo 1 atingido, stop na entrada (", t, ")."); }
            else
               Print("Headshot EA: falha ao mover o stop para a entrada (", t,
                     "). Código ", trade.ResultRetcode(), " - ", trade.ResultRetcodeDescription());
           }
        }
      else
        {
         if(sl <= abertura)
            continue;
         double ask = SymbolInfoDouble(_Symbol, SYMBOL_ASK);
         if(ask <= a1 && novo - ask >= minDist)
           {
            if(trade.PositionModify(t, novo, tp))
              { gBreakevens++;
                Print("Headshot EA: Alvo 1 atingido, stop na entrada (", t, ")."); }
            else
               Print("Headshot EA: falha ao mover o stop para a entrada (", t,
                     "). Código ", trade.ResultRetcode(), " - ", trade.ResultRetcodeDescription());
           }
        }
     }
  }

//+------------------------------------------------------------------+
double CalcularLote(const int dir, const double preco, const double stop)
  {
   double step = SymbolInfoDouble(_Symbol, SYMBOL_VOLUME_STEP);
   double vmin = SymbolInfoDouble(_Symbol, SYMBOL_VOLUME_MIN);
   double vmax = SymbolInfoDouble(_Symbol, SYMBOL_VOLUME_MAX);
   if(step <= 0) step = 0.01;
   int dg = (int)MathMax(0, MathCeil(-MathLog10(step)));

   ENUM_ORDER_TYPE tipo = (dir == 1) ? ORDER_TYPE_BUY : ORDER_TYPE_SELL;

   double lote;
   bool   fixo = (InpLoteFixo > 0);
   if(fixo)
      lote = InpLoteFixo;
   else
     {
      double riscoDinheiro = AccountInfoDouble(ACCOUNT_BALANCE) * InpRiscoPct / 100.0;
      double perda1 = 0.0;
      if(!OrderCalcProfit(tipo, _Symbol, 1.0, preco, stop, perda1))
        {
         Print("Headshot EA: erro ao calcular o risco do lote.");
         return 0.0;
        }
      perda1 = MathAbs(perda1);
      if(perda1 <= 0)
         return 0.0;
      lote = riscoDinheiro / perda1;
     }

   //--- teto manual
   if(InpLoteMax > 0.0 && lote > InpLoteMax)
     {
      Print("Headshot EA: lote ", DoubleToString(lote, dg), " cortado para o teto ",
            DoubleToString(InpLoteMax, dg), ".");
      lote = InpLoteMax;
     }

   //--- TRAVA DE MARGEM
   //--- O risco em dinheiro não diz nada sobre margem. Stop curto em índice
   //--- gera lote grande, e lote grande ocupa margem que a conta não tem:
   //--- a corretora fecha tudo no stop out antes de o stop ser atingido.
   if(InpMargemMaxPct > 0.0)
     {
      double m1 = 0.0;
      if(OrderCalcMargin(tipo, _Symbol, 1.0, preco, m1) && m1 > 0.0)
        {
         double livre = AccountInfoDouble(ACCOUNT_MARGIN_FREE);
         double teto  = livre * InpMargemMaxPct / 100.0;
         double loteM = teto / m1;
         if(loteM < lote)
           {
            gCortesMargem++;
            Print("Headshot EA: margem limita o lote. Pedido ", DoubleToString(lote, dg),
                  " (margem ", DoubleToString(lote * m1, 2), "), permitido ",
                  DoubleToString(loteM, dg), " (", DoubleToString(InpMargemMaxPct, 0),
                  "% de ", DoubleToString(livre, 2), " livres). O risco dessa entrada ",
                  "fica abaixo do que você pediu.");
            lote = loteM;
           }
        }
      else if(!gAvisouMargem)
        {
         gAvisouMargem = true;
         Print("Headshot EA: a corretora não informa a margem do símbolo. ",
               "A trava de margem fica desligada nesta conta.");
        }
     }

   //--- o 1e-9 evita que 0.27 vire 0.26 por causa de arredondamento binário
   lote = MathFloor(lote / step + 1e-9) * step;
   if(lote < vmin)
     {
      if(fixo)
         Print("Headshot EA: o lote fixo (", DoubleToString(InpLoteFixo, dg),
               ") está abaixo do mínimo da corretora (", DoubleToString(vmin, dg),
               "). Entrada ignorada.");
      else
         Print("Headshot EA: lote mínimo passaria do risco ou da margem definidos. ",
               "Entrada ignorada.");
      return 0.0;
     }
   if(lote > vmax)
      lote = vmax;
   return NormalizeDouble(lote, dg);
  }

//+------------------------------------------------------------------+
//| Mesmo cálculo de entrada/stop/alvo do indicador (CalcularNiveis) |
//| idx = candle do sinal (0 = ao vivo, 1 = fechado)                 |
//+------------------------------------------------------------------+
int EnviarOrdem(const int dir, const double preco, const double stop, const double alvo);

//+------------------------------------------------------------------+
//| Espera o preço voltar ao nível que o indicador pede.             |
//| Desiste depois de InpCandlesEspera candles.                      |
//+------------------------------------------------------------------+
void CancelarEspera(const string motivo)
  {
   if(gEspDir == 0)
      return;
   Print("Headshot EA: desisti de esperar ", DoubleToString(gEspEntrada, _Digits),
         " (", motivo, ").");
   gEspDir = 0;
   gEspVenceu++;
  }

void AtenderEspera()
  {
   if(gEspDir == 0)
      return;

   //--- conta os candles que passaram desde o sinal
   datetime agora = iTime(_Symbol, _Period, 0);
   if(agora != gEspUltima)
     {
      gEspUltima = agora;
      gEspCandles++;
      if(gEspCandles > InpCandlesEspera)
        {
         CancelarEspera("o preço não voltou em " + IntegerToString(InpCandlesEspera) + " candles");
         return;
        }
     }

   //--- já estou posicionado nessa direção? então a espera perdeu o sentido
   if(PosicaoNaDirecao(gEspDir))
     {
      gEspDir = 0;
      return;
     }

   double preco = (gEspDir == 1) ? SymbolInfoDouble(_Symbol, SYMBOL_ASK)
                                 : SymbolInfoDouble(_Symbol, SYMBOL_BID);
   if(preco <= 0.0)
      return;

   bool chegou = (gEspDir == 1) ? (preco <= gEspEntrada) : (preco >= gEspEntrada);
   if(!chegou)
      return;

   //--- o preço chegou. Confere se o sinal ainda vale antes de entrar.
   if((gEspDir ==  1 && (preco <= gEspStop || preco >= gEspAlvo)) ||
      (gEspDir == -1 && (preco >= gEspStop || preco <= gEspAlvo)))
     {
      CancelarEspera("o preço furou o stop ou o alvo enquanto eu esperava");
      return;
     }

   int dir = gEspDir;
   gEspDir = 0;                       // sai da espera de um jeito ou de outro
   if(EnviarOrdem(dir, gEspEntrada, gEspStop, gEspAlvo) == HS_EXECUTADO)
     {
      gEspEntrou++;
      gEntradas++;
     }
  }

int AbrirOperacao(const int dir, const int idx)
  {
   double atr[1];
   if(CopyBuffer(hAtr, 0, idx, 1, atr) < 1 || atr[0] <= 0.0)
      return HS_TENTAR_DNV;

   double hA = iHigh(_Symbol, _Period, idx), hB = iHigh(_Symbol, _Period, idx + 1);
   double lA = iLow (_Symbol, _Period, idx), lB = iLow (_Symbol, _Period, idx + 1);
   double entrada = iClose(_Symbol, _Period, idx);
   if(entrada <= 0.0 || lA <= 0.0 || lB <= 0.0)
      return HS_TENTAR_DNV;

   double stop;
   if(dir == 1)
     {
      stop = MathMin(lA, lB) - 0.3 * atr[0];
      if(entrada - stop < atr[0])
         stop = entrada - atr[0];
     }
   else
     {
      stop = MathMax(hA, hB) + 0.3 * atr[0];
      if(stop - entrada < atr[0])
         stop = entrada + atr[0];
     }
   double risco = MathAbs(entrada - stop);
   double alvo  = entrada + dir * risco * gRR;
   stop = NormalizeDouble(stop, _Digits);
   alvo = NormalizeDouble(alvo, _Digits);

   double preco = (dir == 1) ? SymbolInfoDouble(_Symbol, SYMBOL_ASK)
                             : SymbolInfoDouble(_Symbol, SYMBOL_BID);
   if(preco <= 0.0)
      return HS_TENTAR_DNV;

   //--- O indicador pede entrada no fechamento do candle do sinal. A mercado
   //--- o robô paga o preço do momento, que costuma ser pior. Aqui ele espera
   //--- o preço voltar ao nível pedido, por alguns candles.
   if(InpEntrarNoPrecoDoSinal)
     {
      bool jaBom = (dir == 1) ? (preco <= entrada) : (preco >= entrada);
      if(!jaBom)
        {
         gEspDir     = dir;
         gEspEntrada = NormalizeDouble(entrada, _Digits);
         gEspStop    = stop;
         gEspAlvo    = alvo;
         gEspBarra   = iTime(_Symbol, _Period, 0);
         gEspUltima  = gEspBarra;
         gEspCandles = 0;
         Print("Headshot EA: ", (dir == 1 ? "COMPRA" : "VENDA"),
               " esperando o preço do indicador ", DoubleToString(gEspEntrada, _Digits),
               " (agora ", DoubleToString(preco, _Digits), ").");
         return HS_IGNORADO;     // sinal tratado: agora é a espera que manda
        }
      preco = entrada;           // o preço está melhor que o pedido: usa o pedido
     }

   //--- o preço já passou do stop ou do alvo (gap)
   if((dir ==  1 && (preco <= stop || preco >= alvo)) ||
      (dir == -1 && (preco >= stop || preco <= alvo)))
     {
      Print("Headshot EA: preço já fora da faixa do sinal. Entrada ignorada.");
      return HS_IGNORADO;
     }

   double minDist = DistanciaMinimaOrdem();
   if(MathAbs(preco - stop) < minDist || MathAbs(alvo - preco) < minDist)
     {
      Print("Headshot EA: stop ou alvo perto demais do preço para a corretora.");
      return HS_IGNORADO;
     }

   return EnviarOrdem(dir, preco, stop, alvo);
  }

//+------------------------------------------------------------------+
//| Envia a ordem a mercado com os níveis que o indicador desenhou.  |
//+------------------------------------------------------------------+
int EnviarOrdem(const int dir, const double preco, const double stop, const double alvo)
  {
   double lote = CalcularLote(dir, preco, stop);
   if(lote <= 0)
      return HS_IGNORADO;

   bool ok = (dir == 1) ? trade.Buy(lote, _Symbol, 0.0, stop, alvo, "Headshot")
                        : trade.Sell(lote, _Symbol, 0.0, stop, alvo, "Headshot");
   if(ok && (trade.ResultRetcode() == TRADE_RETCODE_DONE ||
             trade.ResultRetcode() == TRADE_RETCODE_PLACED))
     {
      Print("Headshot EA: ", (dir == 1 ? "COMPRA" : "VENDA"), " ", lote,
            " | entrada ", DoubleToString(preco, _Digits),
            " | stop ",    DoubleToString(stop,  _Digits),
            " | alvo ",    DoubleToString(alvo,  _Digits),
            " | margin level ",
            DoubleToString(AccountInfoDouble(ACCOUNT_MARGIN_LEVEL), 0), "%");
      return HS_EXECUTADO;
     }

   Print("Headshot EA: falha na ordem. Código ", trade.ResultRetcode(),
         " - ", trade.ResultRetcodeDescription());
   return HS_TENTAR_DNV;
  }

//+------------------------------------------------------------------+
//| Descobre sozinho quais buffers são a linha e as setas.           |
//|   linha  = buffer com valor em quase todo candle;                |
//|   setas  = buffers com valor em poucos candles. A de compra fica |
//|            abaixo do fechamento, a de venda acima.               |
//| Devolve false enquanto não dá para concluir nada.                |
//+------------------------------------------------------------------+
bool DetectarBuffers()
  {
   int total = Bars(_Symbol, _Period);
   int n = total - 2;
   if(n > 2000) n = 2000;
   if(n < 50)
      return false;

   int cheios[HS_DIAG_BUFFERS];
   int abaixo[HS_DIAG_BUFFERS];
   int acima[HS_DIAG_BUFFERS];
   for(int b = 0; b < HS_DIAG_BUFFERS; b++)
     {
      cheios[b] = 0;
      abaixo[b] = 0;
      acima[b]  = 0;
     }

   for(int b = 0; b < HS_DIAG_BUFFERS; b++)
     {
      int lidos = CopyBuffer(hHS, b, 1, n, gDiagBuf);
      if(lidos <= 0)
         continue;
      for(int i = 0; i < lidos; i++)
        {
         double v = gDiagBuf[i];
         if(v == EMPTY_VALUE || v == 0.0)
            continue;
         cheios[b]++;
         int    s = lidos - i;                 // índice 0 = candle mais antigo
         double c = iClose(_Symbol, _Period, s);
         if(v < c) abaixo[b]++;
         else      acima[b]++;
        }
     }

   //--- a linha é o buffer preenchido na maior parte dos candles
   int linha = -1, maior = 0;
   for(int b = 0; b < HS_DIAG_BUFFERS; b++)
      if(cheios[b] > maior) { maior = cheios[b]; linha = b; }
   if(linha < 0 || maior < n / 3)
      return false;

   //--- as setas são os buffers esparsos: compra embaixo, venda em cima
   int compra = -1, venda = -1;
   for(int b = 0; b < HS_DIAG_BUFFERS; b++)
     {
      if(b == linha || cheios[b] == 0 || cheios[b] > n / 10)
         continue;
      if(abaixo[b] >= acima[b])
        { if(compra < 0 || cheios[b] > cheios[compra]) compra = b; }
      else
        { if(venda < 0 || cheios[b] > cheios[venda]) venda = b; }
     }
   if(compra < 0 || venda < 0)
      return false;

   if(linha != gBufLinha || compra != gBufCompra || venda != gBufVenda)
      Print("Headshot EA: os buffers não eram os esperados. Trocando para ",
            "linha = ", linha, ", compra = ", compra, ", venda = ", venda, ".");
   else
      Print("Headshot EA: buffers confirmados -> linha = ", linha,
            ", compra = ", compra, ", venda = ", venda, ".");
   gBufLinha = linha; gBufCompra = compra; gBufVenda = venda;
   return true;
  }

//+------------------------------------------------------------------+
//| Conta o que cada buffer do indicador tem. Serve para descobrir   |
//| se o indicador está mesmo dando sinal e em quais buffers.        |
//+------------------------------------------------------------------+
void Diagnostico(const string quando)
  {
   int total = Bars(_Symbol, _Period);
   int n = total - 2;
   if(n > 5000) n = 5000;
   if(n < 20)
     {
      Print("Headshot EA: histórico curto demais para o diagnóstico (", total, " candles).");
      return;
     }

   Print("Headshot EA: ===== diagnóstico do indicador (", quando, ") =====");
   Print("Headshot EA: candles no gráfico ", total,
         " | calculados pelo indicador ", BarsCalculated(hHS),
         " | lendo os últimos ", n);

   for(int b = 0; b < HS_DIAG_BUFFERS; b++)
     {
      int lidos = CopyBuffer(hHS, b, 1, n, gDiagBuf);
      if(lidos <= 0)
        {
         Print("Headshot EA: buffer ", b, " -> não existe (CopyBuffer devolveu ", lidos, ")");
         continue;
        }
      int    cheios = 0;
      double menor = 0.0, maior = 0.0;
      for(int i = 0; i < lidos; i++)
        {
         double v = gDiagBuf[i];
         if(v == EMPTY_VALUE || v == 0.0)
            continue;
         if(cheios == 0) { menor = v; maior = v; }
         else            { if(v < menor) menor = v; if(v > maior) maior = v; }
         cheios++;
        }
      string faixa = "";
      if(cheios > 0)
         faixa = " | de " + DoubleToString(menor, _Digits) +
                 " a "    + DoubleToString(maior, _Digits);
      Print("Headshot EA: buffer ", b, " -> ", cheios, " valores em ", lidos, faixa);
     }
   Print("Headshot EA: no momento o robô usa linha = ", gBufLinha,
         ", compra = ", gBufCompra, ", venda = ", gBufVenda, ".");
   Print("Headshot EA: poucos valores nos buffers 2 e 3 = setas. Muitos = linha.");
   Print("Headshot EA: =====================================");
  }

//+------------------------------------------------------------------+
void OnTick()
  {
   //--- 1) stop na entrada quando bate o Alvo 1 (1:1)
   if(gBreakeven)
      GerenciarBreakeven();

   //--- 1b) sinal esperando o preço que o indicador pede
   AtenderEspera();

   //--- Nada de travar por BarsCalculated. Um indicador que devolve 0 em
   //--- OnCalculate deixa BarsCalculated em 0 para sempre, mesmo rodando e
   //--- preenchendo os buffers. Quem decide se há dado é o CopyBuffer.
   if(InpDiagnostico && !gDiagInicio)
     {
      gDiagInicio = true;
      Diagnostico("ao ligar");
     }

   //--- descobre os buffers uma vez por candle, até conseguir.
   //--- Enquanto não consegue, segue com os números dos inputs.
   if(InpBufferAuto && !gBuffersOk)
     {
      datetime tb = iTime(_Symbol, _Period, 0);
      if(tb != gTentouDetectar)
        {
         gTentouDetectar = tb;
         gBuffersOk = DetectarBuffers();
         if(!gBuffersOk)
           {
            gTentativasBuf++;
            if(gTentativasBuf >= HS_MAX_DETECCOES && !gAvisouBuffers)
              {
               gAvisouBuffers = true;
               Print("Headshot EA: não consegui identificar os buffers sozinho em ",
                     gTentativasBuf, " candles. Veja o diagnóstico no começo do log, ",
                     "desligue o InpBufferAuto e informe os números na mão.");
              }
           }
        }
     }

   //--- Procura o sinal no candle ao vivo (0) e, não achando, no candle
   //--- fechado (1). Indicador que só confirma no fechamento nunca marca o
   //--- candle 0, e olhar só ali faz o robô não ver sinal nenhum.
   int    sinal      = 0;
   int    shiftSinal = -1;
   double valLinha   = EMPTY_VALUE;
   int    shiftLinha = -1;
   bool   leuAlgo    = false;

   for(int k = gIdx; k <= 1; k++)
     {
      double b1[1], s1[1], l1[1];
      if(CopyBuffer(hHS, gBufCompra, k, 1, b1) < 1 ||
         CopyBuffer(hHS, gBufVenda,  k, 1, s1) < 1 ||
         CopyBuffer(hHS, gBufLinha,  k, 1, l1) < 1)
         continue;
      leuAlgo = true;
      if(shiftLinha < 0 && l1[0] != EMPTY_VALUE && l1[0] != 0.0)
        {
         valLinha   = l1[0];
         shiftLinha = k;
        }
      if(b1[0] != EMPTY_VALUE && b1[0] != 0.0) { sinal =  1; shiftSinal = k; break; }
      if(s1[0] != EMPTY_VALUE && s1[0] != 0.0) { sinal = -1; shiftSinal = k; break; }
     }

   if(!leuAlgo)
     {
      if(!gAvisouLeitura)
        {
         gAvisouLeitura = true;
         Print("Headshot EA: não consegui ler os buffers ", gBufLinha, ", ",
               gBufCompra, " e ", gBufVenda, " do indicador ",
               "(BarsCalculated = ", BarsCalculated(hHS), "). ",
               "Veja no diagnóstico acima quais buffers têm valor.");
        }
      return;
     }

   if(InpDiagnostico && !gDiagLeitura)
     {
      gDiagLeitura = true;
      Diagnostico("na primeira leitura boa");
     }

   //--- 2) saída quando a linha vira contra.
   //--- Isso NÃO vem do indicador: ele desenha entrada, stop e alvo, e só.
   //--- A regra fecha a operação no meio do caminho, longe do stop, e no
   //--- teste de US30 custou caro. Por isso vem desligada de fábrica.
   if(gSairNaVirada && shiftLinha >= 0)
     {
      double c = iClose(_Symbol, _Period, shiftLinha);
      if(c > 0.0)
         FecharContra(c > valLinha ? 1 : -1, "a linha virou contra");
     }

   //--- 3) sinal do indicador

   if(gIniciando)
     {
      gIniciando = false;
      if(sinal != 0)
        {
         gBarraOperada = iTime(_Symbol, _Period, shiftSinal);
         Print("Headshot EA: já havia sinal no gráfico quando liguei. Esse eu deixo passar.");
        }
     }

   if(sinal == 0)
      return;

   if(!gAvisouOnde)
     {
      gAvisouOnde = true;
      if(shiftSinal == 0)
         Print("Headshot EA: o indicador marca o sinal no candle ao vivo. ",
               "Entrada no mesmo instante.");
      else
         Print("Headshot EA: o indicador só marca o sinal no candle fechado. ",
               "Entrada no primeiro tick do candle seguinte.");
     }

   datetime tSinal = iTime(_Symbol, _Period, shiftSinal);
   if(tSinal == gBarraOperada)
      return;                                   // esse sinal já foi tratado
   if(tSinal != gBarraTentativa)
      gSinaisVistos++;                          // sinal novo, ainda não contado

   //--- vira a mão se estiver posicionado do lado errado
   if(gEspDir != 0 && gEspDir != sinal)
      CancelarEspera("veio sinal contrário");
   FecharContra(sinal, "sinal contrário");

   if(PosicaoNaDirecao(sinal))
     {
      gBarraOperada = tSinal;                   // já está nesse sinal
      return;
     }

   if(tSinal != gBarraTentativa)                // sinal novo: zera o contador
     { gBarraTentativa = tSinal; gTentativas = 0; }

   int r = AbrirOperacao(sinal, shiftSinal);
   if(r == HS_EXECUTADO)
      gEntradas++;
   if(r != HS_TENTAR_DNV)
     {
      gBarraOperada = tSinal;                   // executado ou recusado: não insiste
      return;
     }

   //--- falha de envio: tenta de novo, mas não para sempre
   gTentativas++;
   if(gTentativas >= HS_MAX_TENTATIVAS)
     {
      Print("Headshot EA: a corretora recusou a ordem ", gTentativas,
            " vezes. Desisto desse sinal.");
      gBarraOperada = tSinal;
     }
  }
//+------------------------------------------------------------------+
