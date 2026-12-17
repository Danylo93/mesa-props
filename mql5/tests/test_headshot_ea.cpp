//+------------------------------------------------------------------+
//| test_headshot_ea.cpp                                              |
//| Compila o Headshot_EA.mq5 de verdade (via shim da API do MT5) e   |
//| roda o robô contra um mercado e uma corretora simulados.          |
//+------------------------------------------------------------------+
#include "mql5_shim.h"

Shim g_shim;
bool g_verbose = false;

#include "ea_gerado.h"          // Headshot_EA.mq5 transformado pelo run_tests.sh

//================ mini framework de teste ==========================
static int g_total = 0, g_falhas = 0;
static string g_caso;

static void caso(const string &nome)
  {
   g_caso = nome;
   std::printf("\n  %s\n", nome.c_str());
  }

static void ok(bool cond, const string &msg)
  {
   g_total++;
   if(cond) { std::printf("    .. ok   %s\n", msg.c_str()); return; }
   g_falhas++;
   std::printf("    XX FALHA %s\n", msg.c_str());
  }

static void perto(double a, double b, double tol, const string &msg)
  {
   bool c = MathAbs(a - b) <= tol;
   std::ostringstream o;
   o << msg << "  (obtido " << std::fixed << std::setprecision(4) << a
     << ", esperado " << b << ")";
   ok(c, o.str());
  }

static int contarLog(const string &trecho)
  {
   int n = 0;
   for(size_t i = 0; i < g_shim.logs.size(); i++)
      if(g_shim.logs[i].find(trecho) != string::npos) n++;
   return n;
  }

//================ mercado simulado =================================
static datetime g_relogio = 1000000000LL;

static void addBar(double o, double h, double l, double c, double atr)
  {
   ShimBar b; b.t = g_relogio; b.o = o; b.h = h; b.l = l; b.c = c;
   g_relogio += g_shim.periodSeconds;
   g_shim.bars.push_back(b);
   g_shim.atr.push_back(atr);
   g_shim.linha.push_back(EMPTY_VALUE);
   g_shim.compra.push_back(EMPTY_VALUE);
   g_shim.venda.push_back(EMPTY_VALUE);
   g_shim.bid = c; g_shim.ask = c + g_shim.spread;
  }

static void setSinal(int shift, int dir, double linha)
  {
   int j = g_shim.idx(shift);
   g_shim.linha[j]  = linha;
   g_shim.compra[j] = (dir ==  1) ? g_shim.bars[j].l : EMPTY_VALUE;
   g_shim.venda[j]  = (dir == -1) ? g_shim.bars[j].h : EMPTY_VALUE;
  }

static void setLinha(int shift, double linha)
  { g_shim.linha[g_shim.idx(shift)] = linha; }

// executa o stop/alvo da corretora contra o preço do tick
static void processarSLTP(double preco)
  {
   for(int i = (int)g_shim.pos.size() - 1; i >= 0; i--)
     {
      ShimPos &p = g_shim.pos[i];
      bool bateu = false; double saida = 0.0;
      if(p.type == POSITION_TYPE_BUY)
        {
         if(p.sl > 0 && preco <= p.sl) { bateu = true; saida = p.sl; }
         else if(p.tp > 0 && preco >= p.tp) { bateu = true; saida = p.tp; }
        }
      else
        {
         if(p.sl > 0 && preco >= p.sl) { bateu = true; saida = p.sl; }
         else if(p.tp > 0 && preco <= p.tp) { bateu = true; saida = p.tp; }
        }
      if(!bateu) continue;
      ShimEvent e; e.kind = "sltp"; e.type = p.type; e.volume = p.volume;
      e.price = saida; e.sl = p.sl; e.tp = p.tp; e.ticket = p.ticket;
      e.bar = g_shim.bar(0).t;
      g_shim.eventos.push_back(e);
      g_shim.pos.erase(g_shim.pos.begin() + i);
      g_shim.selecionada = -1;
     }
  }

// tick que NÃO mexe no candle (para asserções exatas)
static void tickPuro(double preco)
  {
   g_shim.bid = preco; g_shim.ask = preco + g_shim.spread;
   OnTick();
   processarSLTP(preco);
  }

// tick que faz o candle 0 andar, como no mercado de verdade
static void tickVivo(double preco)
  {
   ShimBar &b = g_shim.bars.back();
   b.c = preco; b.h = MathMax(b.h, preco); b.l = MathMin(b.l, preco);
   tickPuro(preco);
  }

// mercado realista com o indicador espalhado em buffers arbitrarios
static void mercadoComIndicador(int bl, int bc, int bv, int nb)
  {
   g_shim.periodSeconds = 900;
   g_shim.balance = g_shim.equity = 100000.0;
   double p = 50000.0;
   for(int k = 0; k < nb; k++)
     {
      double o = p, c = p + ((k % 7) - 3) * 10.0;
      double h = MathMax(o, c) + 15.0, l = MathMin(o, c) - 15.0;
      addBar(o, h, l, c, 50.0);
      p = c;
     }
   int n = (int)g_shim.bars.size();
   for(int b = 0; b < 8; b++) g_shim.bufExtra[b].assign(n, EMPTY_VALUE);
   for(int i = 0; i < n; i++)
      g_shim.bufExtra[bl][i] = g_shim.bars[i].l - 100.0;   // linha, todo candle
   for(int i = 20; i < n - 2; i += 37)
      g_shim.bufExtra[bc][i] = g_shim.bars[i].l;           // seta de compra: no low
   for(int i = 35; i < n - 2; i += 41)
      g_shim.bufExtra[bv][i] = g_shim.bars[i].h;           // seta de venda: no high
  }

static void setSinalEm(int bl, int bc, int bv, int shift, int dir, double linha)
  {
   int j = g_shim.idx(shift);
   g_shim.bufExtra[bl][j] = linha;
   g_shim.bufExtra[bc][j] = (dir ==  1) ? g_shim.bars[j].l : EMPTY_VALUE;
   g_shim.bufExtra[bv][j] = (dir == -1) ? g_shim.bars[j].h : EMPTY_VALUE;
  }

//================ preparação =======================================
static void inputsPadrao()
  {
   InpModoSimples        = false;  // os testes controlam cada regra na mao
   InpEntrarNoPrecoDoSinal = false;  // os testes antigos entram a mercado
   InpCandlesEspera        = 3;
   InpNomeIndicador      = "Headshot";
   InpPadroesDoIndicador = false;
   InpBufferAuto         = true;
   InpBufLinha           = 0;
   InpBufCompra          = 2;
   InpBufVenda           = 3;
   InpModo               = HS_AUTO;
   InpPerfil             = HS_EQUILIBRADO;
   InpAtrPeriodo         = 10;
   InpRR                 = 2.0;   // os testes antigos usam o alvo final
   InpEntradaInstantanea = true;
   InpRiscoPct           = 1.0;
   InpLoteFixo           = 0.0;
   InpDiagnostico        = false;
   InpMagic              = 20261112;
   InpDesvio             = 30;
   InpMargemMaxPct       = 20.0;
   InpLoteMax            = 0.0;
   InpBreakeven          = true;
   InpSairNaVirada       = true;   // os testes antigos foram escritos com ela ligada
  }

static bool prepararEA()
  {
   int r = OnInit();
   return r == INIT_SUCCEEDED;
  }

// liga o EA e gasta a trava de partida com um tick sem seta nenhuma,
// que e o estado normal do robo depois de alguns segundos no grafico
static bool ligar()
  {
   if(!prepararEA()) return false;
   tickPuro(g_shim.bar(0).c);
   return true;
  }

static void zerar()
  {
   g_shim.reset();
   g_relogio = 1000000000LL;
   inputsPadrao();
  }

//================ cenário base =====================================
// candle 1: 100 / 101 / 99 / 100
// candle 0: 100 / 102 / 99.5 / 101.5   ATR = 2.0
// compra: stop = min(99.5, 99) - 0.3*2 = 98.40 ; entrada 101.50 ; risco 3.10
//         alvo = 101.50 + 3.10*2 = 107.70 ; A1 = 104.60
static void cenarioCompra()
  {
   addBar(100, 101,  99.0, 100.0, 2.0);
   addBar(100, 102,  99.5, 101.5, 2.0);
  }

//===================================================================
int main(int argc, char **argv)
  {
   g_verbose = (argc > 1 && string(argv[1]) == "-v");
   std::printf("Headshot EA - testes de logica (shim do MT5)\n");

   //--------------------------------------------------------------
   caso("1) OnInit recusa alvo (RR) menor ou igual a zero");
   {
    zerar(); cenarioCompra(); InpRR = 0.0;
    ok(OnInit() == INIT_PARAMETERS_INCORRECT, "RR = 0 nao inicializa");
    InpRR = -1.0;
    ok(OnInit() == INIT_PARAMETERS_INCORRECT, "RR negativo nao inicializa");
   }

   caso("2) OnInit falha se o indicador nao existe");
   {
    zerar(); cenarioCompra(); InpNomeIndicador = "NaoExiste";
    ok(OnInit() == INIT_FAILED, "nome errado -> INIT_FAILED");
    ok(contarLog("nao achei o indicador") + contarLog("achei o indicador") > 0,
       "avisa no log que nao achou o indicador");
   }

   caso("3) periodo do ATR acompanha o timeframe, como no indicador");
   {
    zerar(); g_shim.periodSeconds = 300;   cenarioCompra(); prepararEA();
    ok(g_shim.atrPeriodoPedido == 10, "M5 -> ATR 10");
    zerar(); g_shim.periodSeconds = 3600;  cenarioCompra(); prepararEA();
    ok(g_shim.atrPeriodoPedido == 14, "H1 -> ATR 14");
    zerar(); g_shim.periodSeconds = 86400; cenarioCompra(); prepararEA();
    ok(g_shim.atrPeriodoPedido == 21, "D1 -> ATR 21");
    zerar(); cenarioCompra(); InpModo = HS_CUSTOM; InpAtrPeriodo = 7; prepararEA();
    ok(g_shim.atrPeriodoPedido == 7, "Personalizado -> ATR do usuario");
   }

   caso("4) sinal que ja estava no grafico ao ligar e ignorado");
   {
    zerar(); cenarioCompra(); prepararEA();
    setSinal(0, 1, 97.0);
    tickPuro(101.5);
    ok(g_shim.contar("open") == 0, "nao entra no sinal que ja existia");
    ok(gIniciando == false, "a trava de partida foi consumida");
    ok(gBarraOperada == g_shim.bar(0).t, "o candle do sinal fica marcado");
    ok(contarLog("ja havia sinal no grafico") + contarLog("havia sinal no gr") > 0,
       "registra no log que deixou passar");
   }

   caso("5) entra no instante em que a seta aparece, com os niveis do indicador");
   {
    zerar(); cenarioCompra(); ligar();
    tickPuro(101.5);                       // sem seta: nada acontece
    ok(g_shim.contar("open") == 0, "sem seta nao opera");
    setSinal(0, 1, 97.0);                  // a seta aparece agora
    tickPuro(101.5);
    ok(g_shim.contar("open") == 1, "entrou no mesmo tick da seta");
    const ShimEvent *e = g_shim.primeiro("open");
    if(e)
      {
       ok(e->type == POSITION_TYPE_BUY, "entrou comprado");
       perto(e->price, 101.50, 1e-9, "preco de entrada = ask do tick");
       perto(e->sl,     98.40, 1e-9, "stop = min(low0,low1) - 0.3*ATR");
       perto(e->tp,    107.70, 1e-9, "alvo = entrada + risco * RR");
       perto(e->volume,  0.32, 1e-9, "lote pelo risco de 1%");
      }
   }

   caso("6) a formula do breakeven recupera a entrada do sinal");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    const ShimEvent *e = g_shim.primeiro("open");
    if(e)
      {
       double rr = InpRR;
       double rec = (e->tp + rr * e->sl) / (1.0 + rr);
       double a1  = 2.0 * rec - e->sl;
       perto(rec, 101.50, 1e-9, "e = (TP + RR*SL)/(1+RR) devolve a entrada");
       perto(a1,  104.60, 1e-9, "A1 = 2e - SL e exatamente o 1:1");
       perto(a1 - rec, rec - e->sl, 1e-9, "A1 fica a 1 risco da entrada");
      }
   }

   caso("7) no Alvo 1 o stop vai para o preco de abertura");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    tickPuro(104.59);
    ok(g_shim.contar("modify") == 0, "um tick antes do 1:1 nao mexe no stop");
    tickPuro(104.60);
    ok(g_shim.contar("modify") == 1, "ao tocar o 1:1 move o stop");
    const ShimEvent *m = g_shim.ultimo("modify");
    if(m)
      {
       perto(m->sl, 101.50, 1e-9, "stop foi para o preco de abertura");
       perto(m->tp, 107.70, 1e-9, "alvo final nao mudou");
      }
    tickPuro(105.00); tickPuro(106.00);
    ok(g_shim.contar("modify") == 1, "nao fica remexendo no stop depois");
   }

   caso("8) nao reentra no mesmo candle depois de bater o stop");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "posicao aberta");
    tickPuro(98.40);                       // stop da corretora
    ok(g_shim.contar("sltp") == 1, "stop executado");
    ok(g_shim.pos.size() == 0, "ficou zerado");
    tickPuro(100.0); tickPuro(101.0);      // a seta continua no candle 0
    ok(g_shim.contar("open") == 1, "nao abriu de novo no mesmo candle");
   }

   caso("9) sinal contrario vira a mao");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1 && g_shim.pos[0].type == POSITION_TYPE_BUY, "comprado");
    addBar(101.5, 102, 95, 96.0, 2.0);     // candle novo, virada
    setSinal(0, -1, 99.0);                 // seta de venda, linha acima do preco
    tickPuro(96.0);
    ok(g_shim.contar("close") >= 1, "fechou a compra");
    ok(g_shim.pos.size() == 1 && g_shim.pos[0].type == POSITION_TYPE_SELL,
       "abriu a venda no mesmo tick");
    ok(g_shim.contar("open") == 2, "exatamente duas entradas no total");
   }

   caso("10) fecha quando a linha vira contra, mesmo sem seta");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "comprado");
    addBar(101.5, 102, 98, 99.0, 2.0);
    setLinha(0, 100.0);                    // linha acima do fechamento = baixa
    tickPuro(99.0);
    ok(g_shim.pos.size() == 0, "posicao fechada pela virada da linha");
    ok(contarLog("linha virou") > 0, "registra o motivo no log");
    ok(g_shim.contar("open") == 1, "nao abriu nada novo (nao havia seta)");
   }

   caso("11) tamanho do lote respeita o risco em dinheiro");
   {
    // ATR 10 obriga o piso: stop = entrada - ATR = 90, risco = 10.00 exato
    zerar();
    addBar(100, 101, 99, 100.0, 10.0);
    addBar(100, 101, 99, 100.0, 10.0);
    ligar();
    setSinal(0, 1, 97.0); tickPuro(100.0);
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0, "entrou");
    if(e)
      {
       perto(e->sl, 90.00, 1e-9, "stop no piso do ATR (entrada - ATR)");
       perto(e->tp, 120.00, 1e-9, "alvo a 2x o risco");
       perto(e->volume, 0.10, 1e-9, "1% de 10000 com risco de 10.00 -> 0.10 lote");
       double perda = MathAbs(e->price - e->sl) * e->volume * g_shim.contrato;
       perto(perda, 100.00, 1e-6, "perda no stop = 1% do saldo");
      }
   }

   caso("12) lote fixo tem prioridade sobre o risco");
   {
    zerar(); cenarioCompra(); InpLoteFixo = 0.55; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0 && MathAbs(e->volume - 0.55) < 1e-9, "usou o lote fixo");
   }

   caso("13) lote minimo acima do risco cancela a entrada");
   {
    zerar();
    addBar(100, 101, 99, 100.0, 10.0);
    addBar(100, 101, 99, 100.0, 10.0);
    g_shim.volMin = 1.0;                   // minimo 1.0 contra os 0.10 calculados
    ligar();
    setSinal(0, 1, 97.0); tickPuro(100.0);
    ok(g_shim.contar("open") == 0, "nao operou");
    ok(contarLog("lote minimo") + contarLog("lote m") > 0, "explicou no log");
    tickPuro(100.0);
    ok(g_shim.contar("open") == 0, "e nao fica tentando no mesmo candle");
   }

   caso("14) modo candle fechado: espera o candle do sinal terminar");
   {
    zerar(); cenarioCompra(); InpEntradaInstantanea = false; ligar();
    setSinal(0, 1, 97.0);                  // seta no candle ao vivo
    tickPuro(101.5);
    ok(g_shim.contar("open") == 0, "ignora a seta do candle ao vivo");
    addBar(101.5, 103, 101, 102.0, 2.0);   // o candle do sinal virou o candle 1
    tickPuro(102.0);
    ok(g_shim.contar("open") == 1, "entra quando o candle do sinal fecha");
    const ShimEvent *e = g_shim.primeiro("open");
    if(e)
      {
       perto(e->sl,  98.40, 1e-9, "niveis continuam ancorados no candle do sinal");
       perto(e->tp, 107.70, 1e-9, "alvo ancorado no candle do sinal");
       perto(e->price, 102.00, 1e-9, "execucao sai no preco de agora, nao no do sinal");
      }
   }

   caso("15) preco ja fora da faixa do sinal: ignora e nao insiste");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0);
    tickPuro(130.0);                       // ja passou do alvo (107.70)
    ok(g_shim.contar("open") == 0, "nao entrou");
    ok(contarLog("fora da faixa") == 1, "avisou uma vez");
    tickPuro(130.0); tickPuro(131.0);
    ok(contarLog("fora da faixa") == 1, "nao repete o aviso a cada tick");
   }

   caso("16) falha de envio da ordem: tenta de novo no proximo tick");
   {
    zerar(); cenarioCompra(); ligar();
    g_shim.recusarOrdens = true;
    setSinal(0, 1, 97.0);
    tickPuro(101.5);
    ok(contarLog("falha na ordem") == 1, "primeira tentativa falhou");
    tickPuro(101.5);
    ok(contarLog("falha na ordem") == 2, "tentou de novo");
    g_shim.recusarOrdens = false;
    tickPuro(101.5);
    ok(g_shim.contar("open") == 1, "entrou assim que a corretora aceitou");
   }

   caso("17) BarsCalculated = 0 com buffers legiveis: o robo TEM que operar");
   {
    // era este o bloqueio real: indicador que devolve 0 em OnCalculate,
    // mas preenche os buffers normalmente
    zerar(); cenarioCompra(); ligar();
    g_shim.barsCalculadas = 0;
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.contar("open") == 1, "operou mesmo com BarsCalculated = 0");
   }

   caso("17b) BarsCalculated menor que Bars tambem nao pode travar");
   {
    zerar(); cenarioCompra(); ligar();
    g_shim.barsCalculadas = 1;
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.contar("open") == 1, "operou com BarsCalculated menor que Bars");
   }

   caso("17c) buffers ilegiveis: avisa uma vez, com o BarsCalculated junto");
   {
    zerar(); cenarioCompra(); prepararEA();
    g_shim.compra.clear();                 // buffer 2 nao existe
    g_shim.barsCalculadas = 0;
    tickPuro(101.5); tickPuro(101.5); tickPuro(101.5);
    ok(contarLog("consegui ler") == 1, "um aviso so");
    ok(contarLog("BarsCalculated = 0") >= 1, "o aviso diz quanto o indicador calculou");
    ok(g_shim.contar("open") == 0, "nao operou");
   }

   caso("18) distancia minima da corretora bloqueia stop/alvo colados");
   {
    zerar(); cenarioCompra();
    g_shim.stopsLevel = 2000;              // 2000 pontos * 0.01 = 20.00
    ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5); // risco de 3.10 < 20.00
    ok(g_shim.contar("open") == 0, "nao mandou ordem invalida");
    ok(contarLog("perto demais") > 0, "explicou no log");
   }

   caso("19) nao empilha posicao no mesmo sentido");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "uma posicao");
    addBar(101.5, 104, 101, 103.0, 2.0);
    setSinal(0, 1, 99.0);                  // nova seta de compra
    tickPuro(103.0);
    ok(g_shim.contar("open") == 1, "nao abriu a segunda compra");
    ok(g_shim.pos.size() == 1, "continua com uma so");
   }

   caso("20) venda: espelho exato da compra");
   {
    zerar();
    addBar(100, 101.0, 99, 100.0, 2.0);
    addBar(100, 100.5, 98, 98.5,  2.0);    // stop = max(100.5,101) + 0.6 = 101.60
    ligar();
    setSinal(0, -1, 104.0); tickPuro(98.5);
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0, "entrou");
    if(e)
      {
       ok(e->type == POSITION_TYPE_SELL, "entrou vendido");
       perto(e->sl, 101.60, 1e-9, "stop = max(high0,high1) + 0.3*ATR");
       perto(e->tp,  92.30, 1e-9, "alvo = entrada - risco*RR");
       double rr  = InpRR;
       double rec = (e->tp + rr * e->sl) / (1.0 + rr);
       perto(rec, 98.50, 1e-9, "a formula do breakeven tambem serve na venda");
      }
    // breakeven na venda
    tickPuro(95.40);                        // A1 = 98.50 - 3.10
    ok(g_shim.contar("modify") == 1, "stop na entrada no 1:1 vendido");
    const ShimEvent *m = g_shim.ultimo("modify");
    if(m) perto(m->sl, 98.50, 1e-9, "stop foi para a abertura da venda");
   }

   caso("21) candle andando de verdade: seta no meio do candle");
   {
    zerar();
    addBar(100, 101, 99, 100.0, 2.0);
    addBar(100, 100, 100, 100.0, 2.0);     // candle 0 comecando
    ligar();
    tickVivo(100.2); tickVivo(100.6);
    ok(g_shim.contar("open") == 0, "ainda sem seta");
    setSinal(0, 1, 98.0);
    tickVivo(101.0);
    ok(g_shim.contar("open") == 1, "entrou no tick em que a seta nasceu");
    const ShimEvent *e = g_shim.primeiro("open");
    if(e)
      {
       // candle 0 nesse momento: high 101.0, low 99? nao: low = 100 (abriu em 100)
       // stop = min(low0=100, low1=99) - 0.6 = 98.40 ; entrada 101.00
       perto(e->price, 101.00, 1e-9, "entrada no preco do tick");
       perto(e->sl,     98.40, 1e-9, "stop com os lows ate o momento da seta");
       perto(e->tp,    106.20, 1e-9, "alvo = 101.00 + 2.60*2");
      }
   }

   caso("22) slippage: o breakeven protege o preenchimento real, nao o do sinal");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0);
    tickPuro(102.0);                       // executa 0.50 acima do fechamento do sinal
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0, "entrou");
    if(e)
      {
       perto(e->price, 102.00, 1e-9, "preenchimento real acima da entrada do sinal");
       perto(e->sl,     98.40, 1e-9, "stop continua o do indicador");
       perto(e->tp,    107.70, 1e-9, "alvo continua o do indicador");
      }
    tickPuro(104.60);                      // A1 do sinal
    ok(g_shim.contar("modify") == 1, "breakeven disparou no 1:1 do sinal");
    const ShimEvent *m = g_shim.ultimo("modify");
    if(m) perto(m->sl, 102.00, 1e-9, "stop foi para o preenchimento real, nao para 101.50");
   }

   caso("23) alvo menor que o stop (RR < 1): o alvo chega antes do breakeven");
   {
    zerar(); cenarioCompra(); InpRR = 0.5; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0, "entrou");
    if(e)
      {
       perto(e->tp, 103.05, 1e-9, "alvo = entrada + risco*0.5");
       double rec = (e->tp + 0.5 * e->sl) / 1.5;
       perto(rec, 101.50, 1e-9, "a formula do breakeven ainda devolve a entrada");
       perto(2.0 * rec - e->sl, 104.60, 1e-9, "A1 fica alem do alvo final");
      }
    tickPuro(103.05);
    ok(g_shim.contar("sltp") == 1, "fechou no alvo");
    ok(g_shim.contar("modify") == 0, "nunca chegou a mover o stop");
   }

   caso("24) freeze level grande: o robo nem tenta mover o stop");
   {
    zerar(); cenarioCompra(); ligar();
    g_shim.freezeLevel = 1000;             // 1000 pontos * 0.01 = 10.00
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "entrou");
    tickPuro(104.60);
    ok(g_shim.contar("modify") == 0, "nao mandou modificacao que seria recusada");
    ok(g_shim.pos.size() == 1 && MathAbs(g_shim.pos[0].sl - 98.40) < 1e-9,
       "stop original preservado");
   }

   caso("25) corretora recusa a modificacao: o robo avisa no log");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    g_shim.recusarModificacao = true;
    tickPuro(104.60);
    ok(contarLog("falha ao mover o stop") >= 1, "registrou a falha (nao engoliu)");
    ok(g_shim.pos.size() == 1 && MathAbs(g_shim.pos[0].sl - 98.40) < 1e-9,
       "stop continua onde estava");
    g_shim.recusarModificacao = false;
    tickPuro(104.60);
    ok(g_shim.contar("modify") == 1, "move assim que a corretora aceita");
   }

   caso("26) com spread: compra no ask, breakeven conferido no bid");
   {
    zerar(); cenarioCompra(); g_shim.spread = 0.10; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);  // bid 101.50 / ask 101.60
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0, "entrou");
    if(e)
      {
       perto(e->price, 101.60, 1e-9, "entrou no ask");
       perto(e->volume,  0.31, 1e-9, "lote recalculado com o risco real do ask");
       double perda = MathAbs(e->price - e->sl) * e->volume * g_shim.contrato;
       ok(perda <= 100.0 + 1e-9, "risco no stop nao passa de 1% do saldo");
      }
    tickPuro(104.60);
    const ShimEvent *m = g_shim.ultimo("modify");
    ok(m != 0, "breakeven disparou");
    if(m) perto(m->sl, 101.60, 1e-9, "stop no ask de entrada");
   }

   caso("27) sequencia de varios candles: nunca empilha, nunca pula sinal");
   {
    zerar(); cenarioCompra(); ligar();
    int dir = 1;
    double preco = 101.5;
    for(int k = 0; k < 6; k++)
      {
       addBar(preco, preco + 2.0, preco - 2.0, preco, 2.0);
       setSinal(0, dir, dir == 1 ? preco - 4.0 : preco + 4.0);
       tickPuro(preco);
       ok(g_shim.pos.size() == 1, "exatamente uma posicao aberta");
       ok(g_shim.contar("open") == k + 1, "cada candle gerou exatamente uma entrada");
       dir = -dir;
       preco += (dir == 1 ? -1.0 : 1.0);
      }
    ok(g_shim.contar("open") == 6, "6 entradas, uma por candle de sinal");
    ok(g_shim.pos.size() == 1, "terminou com exatamente uma posicao");
   }

   caso("28) numero magico 0 nao pode ser aceito (confundiria trade manual)");
   {
    zerar(); cenarioCompra(); InpMagic = 0;
    ok(OnInit() == INIT_PARAMETERS_INCORRECT, "magic 0 recusado na inicializacao");
   }

   caso("28b) robo nao toca em posicao manual nem em outro simbolo");
   {
    zerar(); cenarioCompra(); ligar();     // magic valido, o padrao
    ShimPos manual;                        // aberta na mao: magic 0
    manual.ticket = 901; manual.type = POSITION_TYPE_BUY; manual.volume = 1.0;
    manual.open = 100.0; manual.sl = 0.0; manual.tp = 0.0;
    manual.symbol = "TESTE"; manual.magic = 0;
    g_shim.pos.push_back(manual);

    ShimPos outro;                         // mesmo magic, outro simbolo
    outro.ticket = 902; outro.type = POSITION_TYPE_BUY; outro.volume = 1.0;
    outro.open = 50.0; outro.sl = 0.0; outro.tp = 0.0;
    outro.symbol = "OUTRO"; outro.magic = InpMagic;
    g_shim.pos.push_back(outro);

    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 3, "o robo abriu a dele; as outras duas seguem");

    addBar(101.5, 102, 98, 99.0, 2.0);
    setLinha(0, 100.0);                    // linha vira contra
    tickPuro(99.0);

    bool temManual = false, temOutro = false, temRobo = false;
    for(size_t i = 0; i < g_shim.pos.size(); i++)
      {
       if(g_shim.pos[i].ticket == 901) temManual = true;
       if(g_shim.pos[i].ticket == 902) temOutro  = true;
       if(g_shim.pos[i].magic == InpMagic && g_shim.pos[i].symbol == "TESTE") temRobo = true;
      }
    ok(temManual, "a posicao manual continua aberta");
    ok(temOutro,  "a posicao de outro simbolo continua aberta");
    ok(!temRobo,  "so a posicao do proprio robo foi fechada");
   }

   caso("29) risco 0 sem lote fixo nao pode ser aceito");
   {
    zerar(); cenarioCompra(); InpRiscoPct = 0.0; InpLoteFixo = 0.0;
    ok(OnInit() == INIT_PARAMETERS_INCORRECT, "risco 0 e lote 0 recusados");
    zerar(); cenarioCompra(); InpRiscoPct = -1.0; InpLoteFixo = 0.0;
    ok(OnInit() == INIT_PARAMETERS_INCORRECT, "risco negativo recusado");
    zerar(); cenarioCompra(); InpRiscoPct = 0.0; InpLoteFixo = 0.10;
    ok(OnInit() == INIT_SUCCEEDED, "risco 0 com lote fixo e valido");
   }

   caso("30) lote fixo abaixo do minimo da corretora: mensagem propria");
   {
    zerar(); cenarioCompra(); InpLoteFixo = 0.005; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.contar("open") == 0, "nao operou");
    ok(contarLog("lote fixo") > 0, "a mensagem fala do lote fixo, nao do risco");
   }

   caso("31) RR trocado com posicao aberta nao pode antecipar o breakeven");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "entrou com RR 2 (stop 98.40 / alvo 107.70)");
    InpRR = 4.0; OnInit();                 // usuario troca o parametro no grafico
    tickPuro(102.12);                      // 1:1 falso que a formula daria com RR 4
    ok(g_shim.contar("modify") == 0, "nao move o stop antes do 1:1 de verdade");
    tickPuro(104.60);                      // 1:1 real da posicao
    ok(g_shim.contar("modify") == 1, "move no 1:1 de verdade");
    const ShimEvent *m = g_shim.ultimo("modify");
    if(m) perto(m->sl, 101.50, 1e-9, "stop na abertura real");
   }

   caso("32) arredondamento do lote nunca perde um step inteiro");
   {
    zerar(); cenarioCompra();
    InpLoteFixo = 0.0; InpRiscoPct = 0.75;
    int erros = 0, testados = 0; double pior = 0.0;
    for(int b = 1000; b <= 60000; b += 311)
       for(int d = 1; d <= 900; d += 7)
         {
          g_shim.balance = (double)b;
          double preco = 100.0, stop = preco - d * 0.01;
          double risco  = g_shim.balance * InpRiscoPct / 100.0;
          double perda1 = MathAbs(preco - stop) * g_shim.contrato;
          double ideal  = risco / perda1;
          if(ideal < g_shim.volMin || ideal > g_shim.volMax) continue;
          double esperado = MathFloor(ideal / g_shim.volStep + 1e-9) * g_shim.volStep;
          double obtido   = CalcularLote(1, preco, stop);
          testados++;
          double dif = MathAbs(obtido - esperado);
          if(dif > 1e-9) { erros++; if(dif > pior) pior = dif; }
         }
    std::ostringstream o;
    o << testados << " combinacoes de saldo e distancia, " << erros << " erradas";
    ok(erros == 0, o.str());
    if(erros) perto(pior, 0.0, 1e-9, "maior diferenca encontrada");
   }

   caso("33) desvio negativo nao pode ser aceito");
   {
    zerar(); cenarioCompra(); InpDesvio = -1;
    ok(OnInit() == INIT_PARAMETERS_INCORRECT, "desvio negativo recusado");
    zerar(); cenarioCompra(); InpDesvio = 0;
    ok(OnInit() == INIT_SUCCEEDED, "desvio 0 e valido (preco exato)");
   }

   caso("34) recusa teimosa da corretora: o robo desiste em vez de insistir sempre");
   {
    zerar(); cenarioCompra(); ligar();
    g_shim.recusarOrdens = true;
    setSinal(0, 1, 97.0);
    for(int k = 0; k < 40; k++) tickPuro(101.5);
    ok(contarLog("falha na ordem") == 5, "parou em 5 tentativas, nao 40");
    ok(contarLog("Desisto desse sinal") == 1, "avisou que desistiu, uma vez so");
    g_shim.recusarOrdens = false;
    tickPuro(101.5);
    ok(g_shim.contar("open") == 0, "nao reabre o sinal que ja foi descartado");
   }

   caso("35) diagnostico sai ao ligar e na primeira leitura boa, e para");
   {
    zerar(); g_shim.periodSeconds = 900;
    for(int k = 0; k < 60; k++) addBar(100, 101, 99, 100.0, 2.0);
    InpDiagnostico = true; prepararEA();
    tickPuro(100.0);
    ok(contarLog("ao ligar") >= 1, "relatorio do primeiro tick");
    ok(contarLog("primeira leitura boa") >= 1, "relatorio da primeira leitura boa");
    int antes = (int)g_shim.logs.size();
    for(int k = 0; k < 10; k++) tickPuro(100.0);
    ok((int)g_shim.logs.size() == antes, "nao repete em mais 10 ticks");
    setSinal(0, 1, 97.0); tickPuro(100.0);
    ok(g_shim.contar("open") == 1, "opera normalmente depois do diagnostico");
   }

   caso("36a) setas em buffer errado, buffers 2 e 3 vazios: so o relatorio denuncia");
   {
    zerar(); g_shim.periodSeconds = 900;
    for(int k = 0; k < 60; k++) addBar(100, 101, 99, 100.0, 2.0);
    // indicador com as setas nos buffers 1 e 4; 2 e 3 existem, porem vazios
    g_shim.bufExtra[1].assign(g_shim.bars.size(), EMPTY_VALUE);
    g_shim.bufExtra[4].assign(g_shim.bars.size(), EMPTY_VALUE);
    g_shim.bufExtra[1][g_shim.bars.size() - 2] = 99.0;
    g_shim.bufExtra[4][g_shim.bars.size() - 5] = 101.0;
    InpDiagnostico = true; prepararEA();
    tickPuro(100.0); tickPuro(100.0); tickPuro(100.0);
    ok(g_shim.contar("open") == 0, "nenhuma operacao, como no teste real");
    ok(contarLog("buffer 1 -> 1 valores") >= 1, "o relatorio aponta a seta no buffer 1");
    ok(contarLog("buffer 4 -> 1 valores") >= 1, "o relatorio aponta a seta no buffer 4");
    ok(contarLog("buffer 2 -> 0 valores") >= 1, "e mostra o buffer 2 vazio");
    ok(contarLog("buffer 3 -> 0 valores") >= 1, "e mostra o buffer 3 vazio");
    ok(contarLog("consegui ler") == 0, "sem falha de leitura: os buffers existem");
   }

   caso("36b) buffer que nem existe: o robo avisa, uma vez so");
   {
    zerar(); g_shim.periodSeconds = 900;
    for(int k = 0; k < 60; k++) addBar(100, 101, 99, 100.0, 2.0);
    g_shim.compra.clear();                 // indicador sem o buffer 2
    InpDiagnostico = true; prepararEA();
    tickPuro(100.0); tickPuro(100.0); tickPuro(100.0);
    ok(contarLog("consegui ler") == 1, "avisou uma vez so");
    ok(contarLog("buffer 2 -> n") >= 1, "o relatorio diz que o buffer 2 nao existe");
    ok(g_shim.contar("open") == 0, "nao operou");
   }

   caso("37) resumo no fim do teste conta sinais e entradas");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    addBar(101.5, 102, 95, 96.0, 2.0);
    setSinal(0, -1, 99.0); tickPuro(96.0);
    OnDeinit(0);
    ok(contarLog("sinais vistos 2") >= 1, "contou os 2 sinais");
    ok(contarLog("entradas 2") >= 1, "contou as 2 entradas");
   }

   caso("38) padroes do indicador: nenhum parametro vai no iCustom");
   {
    zerar(); cenarioCompra(); InpPadroesDoIndicador = true;
    ok(prepararEA(), "inicializou");
    ok(g_shim.paramsIndicador == 0, "iCustom chamado so com simbolo, periodo e nome");
    ok(contarLog("padr") >= 1, "o log diz em que modo o indicador esta rodando");
   }

   caso("39) modo manual: os 26 parametros continuam indo na ordem");
   {
    zerar(); cenarioCompra(); InpPadroesDoIndicador = false;
    ok(prepararEA(), "inicializou");
    ok(g_shim.paramsIndicador == 26, "26 parametros passados ao indicador");
   }

   caso("40) com os padroes do indicador, o ATR segue a regra automatica");
   {
    zerar(); g_shim.periodSeconds = 900; cenarioCompra();
    InpPadroesDoIndicador = true; InpModo = HS_CUSTOM; InpAtrPeriodo = 7;
    prepararEA();
    ok(g_shim.atrPeriodoPedido == 14, "M15 -> ATR 14, nao o 7 do personalizado");
    zerar(); g_shim.periodSeconds = 900; cenarioCompra();
    InpPadroesDoIndicador = false;
   InpBufferAuto         = true;
   InpBufLinha           = 0;
   InpBufCompra          = 2;
   InpBufVenda           = 3; InpModo = HS_CUSTOM; InpAtrPeriodo = 7;
    prepararEA();
    ok(g_shim.atrPeriodoPedido == 7, "no modo manual o personalizado vale");
   }

   caso("41) descobre os buffers nos lugares padrao (0, 2, 3)");
   {
    zerar(); mercadoComIndicador(0, 2, 3, 300); ligar();
    ok(gBufLinha == 0 && gBufCompra == 2 && gBufVenda == 3, "linha 0, compra 2, venda 3");
    ok(contarLog("buffers confirmados") >= 1, "o log confirma, sem alarde");
   }

   caso("42) setas em buffers fora do padrao: descobre e passa a operar");
   {
    zerar(); mercadoComIndicador(0, 1, 2, 300); ligar();
    ok(gBufLinha == 0 && gBufCompra == 1 && gBufVenda == 2, "achou linha 0, compra 1, venda 2");
    ok(contarLog("nao eram os esperados") + contarLog("eram os esperados") >= 1,
       "avisa que trocou");
    double c = g_shim.bar(0).c;
    setSinalEm(0, 1, 2, 0, 1, c - 200.0);
    tickPuro(c);
    ok(g_shim.contar("open") == 1, "abriu a ordem no sinal");
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0 && e->type == POSITION_TYPE_BUY, "comprado, como manda a seta");
   }

   caso("43) buffers espalhados (linha 4, compra 6, venda 2)");
   {
    zerar(); mercadoComIndicador(4, 6, 2, 300); ligar();
    ok(gBufLinha == 4,  "linha no 4");
    ok(gBufCompra == 6, "compra no 6");
    ok(gBufVenda == 2,  "venda no 2");
    double c = g_shim.bar(0).c;
    setSinalEm(4, 6, 2, 0, -1, c + 200.0);
    tickPuro(c);
    const ShimEvent *e = g_shim.primeiro("open");
    ok(e != 0 && e->type == POSITION_TYPE_SELL, "vendido, como manda a seta");
   }

   caso("44) com Auto desligado, o robo obedece os numeros dos inputs");
   {
    zerar(); mercadoComIndicador(0, 1, 2, 300);
    InpBufferAuto = false;                 // e os inputs apontam para 0, 2, 3
    prepararEA();
    double c = g_shim.bar(0).c;
    tickPuro(c); tickPuro(c);
    ok(gBufCompra == 2 && gBufVenda == 3, "nao mexeu nos numeros");
    setSinalEm(0, 1, 2, 0, 1, c - 200.0);
    tickPuro(c);
    ok(g_shim.contar("open") == 0, "nao opera, porque esta olhando no lugar errado");
   }

   caso("45) historico curto: nao chuta buffer e nao quebra");
   {
    zerar(); cenarioCompra();              // so 2 candles
    ligar();
    ok(gBufLinha == 0 && gBufCompra == 2 && gBufVenda == 3, "mantem os inputs");
    ok(contarLog("buffers") == 0, "nao anuncia descoberta nenhuma");
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.contar("open") == 1, "e continua operando normalmente");
   }

   caso("46) deteccao que nunca conclui acaba avisando, uma vez so");
   {
    zerar(); g_shim.periodSeconds = 900;
    for(int k = 0; k < 300; k++) addBar(100, 101, 99, 100.0, 2.0);
    // indicador sem buffer nenhum preenchido: nao da para classificar nada
    for(int b = 0; b < 8; b++) g_shim.bufExtra[b].assign(g_shim.bars.size(), EMPTY_VALUE);
    prepararEA();
    for(int k = 0; k < 60; k++)
      { addBar(100, 101, 99, 100.0, 2.0);
        g_shim.bufExtra[0].push_back(EMPTY_VALUE);
        for(int b = 1; b < 8; b++) g_shim.bufExtra[b].push_back(EMPTY_VALUE);
        tickPuro(100.0); }
    ok(contarLog("identificar os buffers") == 1, "avisou uma vez depois de insistir");
    ok(gBufLinha == 0 && gBufCompra == 2 && gBufVenda == 3, "seguiu com os inputs");
   }

   caso("47) O CASO REAL: indicador que so marca o candle fechado");
   {
    zerar(); cenarioCompra(); ligar();     // InpEntradaInstantanea = true
    addBar(101.5, 103, 101, 102.0, 2.0);   // candle novo; o do sinal virou shift 1
    setSinal(1, 1, 97.0);                  // seta no candle FECHADO, nunca no 0
    tickPuro(102.0);
    ok(g_shim.contar("open") == 1, "achou a seta no candle fechado e operou");
    const ShimEvent *e = g_shim.primeiro("open");
    if(e)
      {
       perto(e->sl,  98.40, 1e-9, "stop ancorado no candle do sinal");
       perto(e->tp, 107.70, 1e-9, "alvo ancorado no candle do sinal");
       perto(e->price, 102.00, 1e-9, "executado no preco do primeiro tick do candle novo");
      }
    ok(contarLog("candle fechado") >= 1, "o log diz onde o indicador marca");
   }

   caso("48) a mesma seta nao entra duas vezes ao passar do candle 0 para o 1");
   {
    zerar(); cenarioCompra(); ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.contar("open") == 1, "entrou com a seta no candle ao vivo");
    ok(contarLog("candle ao vivo") >= 1, "o log identificou o estilo do indicador");
    addBar(101.5, 103, 101, 102.0, 2.0);   // a MESMA seta agora esta no shift 1
    tickPuro(102.0); tickPuro(102.5); tickPuro(103.0);
    ok(g_shim.contar("open") == 1, "nao entrou de novo na mesma seta");
   }

   caso("49) seta no candle fechado tambem respeita o limite de uma por sinal");
   {
    zerar(); cenarioCompra(); ligar();
    addBar(101.5, 103, 101, 102.0, 2.0);
    setSinal(1, 1, 97.0);
    tickPuro(102.0);
    ok(g_shim.pos.size() == 1, "abriu");
    tickPuro(98.40);                       // stop da corretora
    ok(g_shim.contar("sltp") == 1, "stopado");
    tickPuro(100.0); tickPuro(101.0);      // a seta continua no shift 1
    ok(g_shim.contar("open") == 1, "nao reabriu no mesmo sinal");
   }

   caso("50) modo so-fechado ignora a seta do candle ao vivo, como antes");
   {
    zerar(); cenarioCompra(); InpEntradaInstantanea = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.contar("open") == 0, "ignorou a seta do candle ao vivo");
    addBar(101.5, 103, 101, 102.0, 2.0);
    tickPuro(102.0);
    ok(g_shim.contar("open") == 1, "entrou quando o candle do sinal fechou");
   }

   //================================================================
   // O STOP OUT REAL: risco em dinheiro nao limita margem
   //================================================================
   caso("51) sem margem informada o lote segue so o risco (como antes)");
   {
    zerar(); cenarioCompra();
    g_shim.margemPorLote = 0.0;            // OrderCalcMargin falha
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "abriu");
    // risco 1% de 100000 = 1000 ; perda por lote = 3.10*100 = 310 -> 3.22
    perto(g_shim.pos[0].volume, 0.32, 0.005, "lote pelo risco puro");
    ok(contarLog("informa a margem") == 1, "avisou uma vez");
   }

   caso("52) margem apertada corta o lote antes de a corretora dar stop out");
   {
    zerar(); cenarioCompra();
    g_shim.margemPorLote = 5000.0;         // 1 lote ocupa 5000 de margem
    g_shim.margemLivre   = 100000.0;       // teto 20% = 20000 -> 4.00 lotes
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "abriu mesmo assim");
    perto(g_shim.pos[0].volume, 0.32, 0.005, "risco ja cabia na margem, nao mexeu");
   }

   caso("53) o caso do US30: stop curto pede lote que a margem nao aguenta");
   {
    zerar(); cenarioCompra();
    g_shim.margemPorLote = 2000.0;         // 1 lote ocupa 2000 de margem
    g_shim.margemLivre   = 1000.0;         // 20% de 1000 = 200 -> 0.10 lote
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "abriu");
    perto(g_shim.pos[0].volume, 0.10, 0.005, "lote cortado para o que a margem permite");
    ok(contarLog("margem limita o lote") == 1, "disse que cortou e por que");
   }

   caso("54) margem tao curta que nem o lote minimo cabe: nao abre");
   {
    zerar(); cenarioCompra();
    g_shim.margemPorLote = 100000.0;
    g_shim.margemLivre   = 100.0;
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.empty(), "nao abriu nada");
    ok(contarLog("Entrada ignorada") >= 1, "explicou que ignorou a entrada");
   }

   caso("55) trava desligada (0%) volta ao comportamento antigo");
   {
    zerar(); cenarioCompra();
    InpMargemMaxPct = 0.0;
    g_shim.margemPorLote = 100000.0; g_shim.margemLivre = 100.0;
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "abriu sem olhar margem");
    perto(g_shim.pos[0].volume, 0.32, 0.005, "lote inteiro pelo risco");
   }

   caso("56) a trava vale tambem para lote fixo");
   {
    zerar(); cenarioCompra();
    InpLoteFixo = 10.0;
    g_shim.margemPorLote = 1000.0; g_shim.margemLivre = 10000.0;  // teto 2000 -> 2 lotes
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "abriu");
    perto(g_shim.pos[0].volume, 2.00, 0.005, "lote fixo tambem respeita a margem");
   }

   caso("57) teto de lote manual");
   {
    zerar(); cenarioCompra(); InpLoteMax = 0.20;
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "abriu");
    perto(g_shim.pos[0].volume, 0.20, 0.005, "cortou no teto");
    ok(contarLog("cortado para o teto") == 1, "avisou o corte");
   }

   caso("58) teto de lote acima do calculado nao atrapalha");
   {
    zerar(); cenarioCompra(); InpLoteMax = 50.0;
    ligar(); setSinal(0, 1, 97.0); tickPuro(101.5);
    perto(g_shim.pos[0].volume, 0.32, 0.005, "manteve o lote do risco");
   }

   caso("59) parametros de margem invalidos sao recusados no OnInit");
   {
    zerar(); cenarioCompra(); InpMargemMaxPct = -1.0;
    ok(!prepararEA(), "recusou margem negativa");
    zerar(); cenarioCompra(); InpMargemMaxPct = 101.0;
    ok(!prepararEA(), "recusou margem acima de 100%");
    zerar(); cenarioCompra(); InpLoteMax = -1.0;
    ok(!prepararEA(), "recusou teto de lote negativo");
    zerar(); cenarioCompra(); InpMargemMaxPct = 100.0;
    ok(prepararEA(), "100% e valido (usa toda a margem livre)");
   }

   //================================================================
   // Breakeven e saida na virada viraram opcionais
   //================================================================
   caso("60) saida na virada desligada: a posicao segue ate o stop");
   {
    zerar(); cenarioCompra(); InpSairNaVirada = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "abriu comprado");
    // linha acima do fechamento = virou contra a compra
    addBar(101.5, 102, 100.0, 100.5, 2.0); setLinha(1, 103.0); setLinha(0, 103.0);
    tickPuro(100.5); tickPuro(100.0);
    ok(g_shim.pos.size() == 1, "nao fechou na virada");
    ok(contarLog("linha virou contra") == 0, "nem registrou a regra");
    tickPuro(98.40);
    ok(g_shim.contar("sltp") == 1, "so saiu no stop do indicador");
   }

   caso("61) saida na virada ligada continua fechando, como antes");
   {
    zerar(); cenarioCompra(); InpSairNaVirada = true; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    addBar(101.5, 102, 100.0, 100.5, 2.0); setLinha(1, 103.0); setLinha(0, 103.0);
    tickPuro(100.5);
    ok(g_shim.pos.empty(), "fechou na virada");
    ok(contarLog("linha virou contra") == 1, "registrou o motivo");
   }

   caso("62) breakeven desligado: o stop nao se mexe no 1:1");
   {
    zerar(); cenarioCompra(); InpBreakeven = false; InpSairNaVirada = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    double sl0 = g_shim.pos[0].sl;
    tickPuro(104.60); tickPuro(105.0);       // passou do Alvo 1 (1:1)
    ok(g_shim.pos.size() == 1, "segue aberta");
    perto(g_shim.pos[0].sl, sl0, 0.0001, "stop continua no lugar do indicador");
    ok(contarLog("Alvo 1 atingido") == 0, "nao mexeu no stop");
    tickPuro(107.70);
    ok(g_shim.contar("sltp") == 1, "foi ate o alvo");
   }

   caso("63) breakeven ligado continua subindo o stop, como antes");
   {
    zerar(); cenarioCompra(); InpBreakeven = true; InpSairNaVirada = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    tickPuro(104.60);
    perto(g_shim.pos[0].sl, 101.5, 0.0001, "stop foi para a entrada");
    ok(contarLog("Alvo 1 atingido") == 1, "registrou");
   }

   caso("64) com os dois desligados o robo so faz entrada, stop e alvo");
   {
    zerar(); cenarioCompra(); InpBreakeven = false; InpSairNaVirada = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    double sl0 = g_shim.pos[0].sl, tp0 = g_shim.pos[0].tp;
    addBar(101.5, 106, 101, 105.0, 2.0); setLinha(1, 110.0); setLinha(0, 110.0);
    tickPuro(105.0); tickPuro(106.0); tickPuro(104.0);
    ok(g_shim.pos.size() == 1, "nada fechou a posicao no meio");
    perto(g_shim.pos[0].sl, sl0, 0.0001, "stop intocado");
    perto(g_shim.pos[0].tp, tp0, 0.0001, "alvo intocado");
    ok(contarLog("modify") == 0, "nenhuma modificacao enviada");
   }

   caso("65) virar a mao no sinal contrario vale mesmo com tudo desligado");
   {
    zerar(); cenarioCompra(); InpBreakeven = false; InpSairNaVirada = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(g_shim.pos.size() == 1, "comprado");
    addBar(101.5, 103, 101, 102.0, 2.0); setSinal(0, -1, 104.0); tickPuro(102.0);
    ok(contarLog("sinal contr") == 1, "fechou a compra no sinal de venda");
    ok(g_shim.pos.size() == 1 && g_shim.pos[0].type == POSITION_TYPE_SELL, "virou vendido");
   }

   caso("66) o resumo final conta cada regra separadamente");
   {
    zerar(); cenarioCompra(); InpSairNaVirada = true; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    tickPuro(104.60);                        // breakeven
    addBar(101.5, 105, 101, 104.0, 2.0); setLinha(1, 106.0); setLinha(0, 106.0);
    tickPuro(104.0);                         // virada da linha
    OnDeinit(0);
    ok(contarLog("RESUMO") == 1, "imprimiu o resumo");
    ok(contarLog("breakevens acionados 1") == 1, "contou o breakeven");
    ok(contarLog("virada da linha 1") == 1, "contou a saida na virada");
    ok(contarLog("breakeven LIGADO") == 1, "registrou a configuracao usada");
   }

   caso("67) o resumo conta o corte de margem e o sinal contrario");
   {
    zerar(); cenarioCompra(); InpSairNaVirada = false;
    g_shim.margemPorLote = 2000.0; g_shim.margemLivre = 1000.0;
    ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    addBar(101.5, 103, 101, 102.0, 2.0); setSinal(0, -1, 104.0); tickPuro(102.0);
    OnDeinit(0);
    ok(contarLog("cortados pela margem 2") == 1, "contou os dois cortes");
    ok(contarLog("sinal contrário 1") == 1, "contou a virada de mao");
    ok(contarLog("virada da linha 0") == 1, "zero saidas na virada, como esperado");
   }

   caso("68) o retrato da conta sai no log ao ligar");
   {
    zerar(); cenarioCompra();
    g_shim.alavancagem = 25; g_shim.soCall = 100.0; g_shim.soSo = 50.0;
    g_shim.soModo = ACCOUNT_STOPOUT_MODE_PERCENT;
    ligar();
    ok(contarLog("alavancagem 1:25") == 1, "registrou a alavancagem");
    ok(contarLog("stop out 50.00%") == 1, "registrou o nivel de stop out");
    ok(contarLog("SÍMBOLO ->") == 1, "registrou os dados do simbolo");
   }

   caso("69) stop out em dinheiro e identificado como tal");
   {
    zerar(); cenarioCompra();
    g_shim.soModo = ACCOUNT_STOPOUT_MODE_MONEY; g_shim.soSo = 2000.0;
    ligar();
    ok(contarLog("stop out 2000.00 em dinheiro") == 1, "nao confundiu % com dinheiro");
   }

   caso("70) cada entrada registra o margin level do momento");
   {
    zerar(); cenarioCompra(); g_shim.margemNivel = 1082.0; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    ok(contarLog("margin level 1082%") == 1, "margin level junto da entrada");
   }

   caso("71) o log diz qual tamanho de posicao esta valendo");
   {
    zerar(); cenarioCompra(); InpLoteFixo = 1.0; InpRiscoPct = 0.0; ligar();
    ok(contarLog("LOTE FIXO de 1.00") == 1, "anunciou o lote fixo ao ligar");
    setSinal(0, 1, 97.0); tickPuro(101.5);
    OnDeinit(0);
    ok(contarLog("lote fixo de 1.00") == 1, "repetiu no resumo final");
    ok(contarLog("risco de") == 0, "nao falou em risco, que esta desligado");
   }

   caso("72) com risco ligado o log mostra o risco, nao um lote");
   {
    zerar(); cenarioCompra(); InpLoteFixo = 0.0; InpRiscoPct = 1.0; ligar();
    ok(contarLog("risco de 1.00% do saldo") >= 1, "anunciou o risco");
    ok(contarLog("LOTE FIXO") == 0, "nao falou em lote fixo");
   }

   caso("73) alvo no 1:1 fecha no primeiro alvo do indicador");
   {
    zerar(); cenarioCompra(); InpRR = 1.0; InpBreakeven = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    // entrada 101.50, stop 98.40, risco 3.10 -> alvo 1:1 = 104.60
    perto(g_shim.pos[0].tp, 104.60, 0.01, "alvo no 1:1, nao no 2:1");
    perto(g_shim.pos[0].sl,  98.40, 0.01, "stop continua o do indicador");
    ok(contarLog("Alvo 1 do indicador") == 1, "o log diz que e o primeiro alvo");
    tickPuro(104.60);
    ok(g_shim.contar("sltp") == 1, "fechou no primeiro alvo");
   }

   caso("74) alvo no 2:1 continua disponivel");
   {
    zerar(); cenarioCompra(); InpRR = 2.0; InpBreakeven = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    perto(g_shim.pos[0].tp, 107.70, 0.01, "alvo final");
    ok(contarLog("Alvo 1 do indicador") == 0, "nao se anuncia como primeiro alvo");
   }

   caso("75) breakeven com alvo 1:1 e avisado como inutil");
   {
    zerar(); cenarioCompra(); InpRR = 1.0; InpBreakeven = true; ligar();
    ok(contarLog("não serve para nada") == 1, "avisou a combinacao sem sentido");
   }

   caso("76) modo simples manda, mesmo com os outros campos marcados");
   {
    zerar(); cenarioCompra();
    InpModoSimples = true;
    InpRR = 2.0; InpBreakeven = true; InpSairNaVirada = true;  // tudo ligado
    ligar();
    ok(contarLog("MODO SIMPLES LIGADO") == 1, "anunciou o modo");
    ok(contarLog("breakeven no 1:1 desligado") == 1, "ignorou o breakeven marcado");
    ok(contarLog("virada da linha desligada") == 1, "ignorou a saida na virada");
    setSinal(0, 1, 97.0); tickPuro(101.5);
    perto(g_shim.pos[0].tp, 104.60, 0.01, "alvo no 1:1, ignorando o RR 2.0");
    tickPuro(104.00);
    ok(contarLog("Alvo 1 atingido") == 0, "nao mexeu no stop");
    addBar(101.5, 105, 101, 104.0, 2.0); setLinha(1, 110.0); setLinha(0, 110.0);
    tickPuro(104.0);
    ok(g_shim.pos.size() == 1, "nao fechou na virada");
   }

   caso("77) modo simples desligado devolve o controle aos campos");
   {
    zerar(); cenarioCompra();
    InpModoSimples = false; InpRR = 2.0; InpBreakeven = true;
    ligar();
    setSinal(0, 1, 97.0); tickPuro(101.5);
    perto(g_shim.pos[0].tp, 107.70, 0.01, "voltou ao alvo 2:1");
    tickPuro(104.60);
    ok(contarLog("Alvo 1 atingido") == 1, "breakeven voltou a agir");
   }

   caso("78) modo simples nao exige RR valido nos campos");
   {
    zerar(); cenarioCompra(); InpModoSimples = true; InpRR = 0.0;
    ok(prepararEA(), "ligou mesmo com o campo de alvo zerado");
    zerar(); cenarioCompra(); InpModoSimples = false; InpRR = 0.0;
    ok(!prepararEA(), "sem o modo simples, alvo zerado continua recusado");
   }

   //================================================================
   // Entrar no preco que o indicador pede
   //================================================================
   caso("79) preco pior que o pedido: espera, nao entra a mercado");
   {
    zerar(); cenarioCompra(); InpEntrarNoPrecoDoSinal = true; InpRR = 1.0; ligar();
    setSinal(0, 1, 97.0);
    tickPuro(103.0);                       // bem acima do pedido (101.50)
    ok(g_shim.pos.empty(), "nao entrou no preco ruim");
    ok(contarLog("esperando o preço do indicador") == 1, "avisou que esta esperando");
    tickPuro(102.0);
    ok(g_shim.pos.empty(), "continua esperando acima do preco");
    tickPuro(101.50);                      // o preco voltou
    ok(g_shim.pos.size() == 1, "entrou quando o preco chegou");
    perto(g_shim.pos[0].sl,  98.40, 0.01, "stop do indicador");
    perto(g_shim.pos[0].tp, 104.60, 0.01, "alvo 1:1 do indicador");
   }

   caso("80) preco ja melhor que o pedido: entra na hora");
   {
    zerar(); cenarioCompra(); InpEntrarNoPrecoDoSinal = true; ligar();
    setSinal(0, 1, 97.0);
    tickPuro(100.50);                      // melhor que os 101.50 pedidos
    ok(g_shim.pos.size() == 1, "entrou sem esperar");
    ok(contarLog("esperando o preço") == 0, "nao precisou esperar");
   }

   caso("81) a espera vence depois dos candles combinados");
   {
    zerar(); cenarioCompra(); InpEntrarNoPrecoDoSinal = true;
    InpCandlesEspera = 2; ligar();
    setSinal(0, 1, 97.0); tickPuro(103.0);
    ok(contarLog("esperando o preço") == 1, "esperando");
    for(int k = 0; k < 3; k++)
      { addBar(103, 104, 102.5, 103.5, 2.0); tickPuro(103.5); }
    ok(contarLog("desisti de esperar") == 1, "desistiu");
    ok(g_shim.pos.empty(), "nao entrou");
    tickPuro(101.50);                      // o preco volta tarde demais
    ok(g_shim.pos.empty(), "nao entra depois de desistir");
   }

   caso("82) sinal contrario cancela a espera");
   {
    zerar(); cenarioCompra(); InpEntrarNoPrecoDoSinal = true; ligar();
    setSinal(0, 1, 97.0); tickPuro(103.0);
    ok(contarLog("esperando o preço") == 1, "esperando a compra");
    addBar(103, 104, 102, 102.5, 2.0); setSinal(0, -1, 105.0);
    tickPuro(102.5);
    ok(contarLog("veio sinal contrário") == 1, "cancelou a espera");
   }

   caso("83) venda espera o preco subir ate o pedido");
   {
    zerar();
    addBar(100, 101,  99.0, 100.0, 2.0);
    addBar(100, 102,  99.5,  98.5, 2.0);   // venda: entrada 98.50
    g_shim.balance = g_shim.equity = 10000.0;
    InpEntrarNoPrecoDoSinal = true; ligar();
    setSinal(0, -1, 101.0);
    tickPuro(97.0);                        // abaixo do pedido: ruim para vender
    ok(g_shim.pos.empty(), "nao vendeu barato");
    ok(contarLog("esperando o preço") == 1, "esperando subir");
    tickPuro(98.50);
    ok(g_shim.pos.size() == 1, "vendeu no preco do indicador");
    ok(g_shim.pos[0].type == POSITION_TYPE_SELL, "e uma venda");
   }

   caso("84) o preco fura o stop durante a espera: desiste");
   {
    zerar(); cenarioCompra(); InpEntrarNoPrecoDoSinal = true; ligar();
    setSinal(0, 1, 97.0); tickPuro(103.0);
    tickPuro(98.00);                       // passou do stop 98.40 sem parar no 101.50
    ok(g_shim.pos.empty(), "nao entrou com o sinal ja furado");
    ok(contarLog("furou o stop") == 1, "explicou por que desistiu");
   }

   caso("85) o resumo conta esperas atendidas e vencidas");
   {
    zerar(); cenarioCompra(); InpEntrarNoPrecoDoSinal = true; ligar();
    setSinal(0, 1, 97.0); tickPuro(103.0); tickPuro(101.50);
    OnDeinit(0);
    ok(contarLog("esperas atendidas no preço do indicador 1") == 1, "contou a atendida");
    ok(contarLog("vencidas sem entrar 0") == 1, "contou as vencidas");
   }

   caso("86) desligado, entra a mercado como antes");
   {
    zerar(); cenarioCompra(); InpEntrarNoPrecoDoSinal = false; ligar();
    setSinal(0, 1, 97.0); tickPuro(103.0);
    ok(g_shim.pos.size() == 1, "entrou no preco do momento");
    ok(contarLog("esperando o preço") == 0, "nao esperou nada");
   }

   //--------------------------------------------------------------
   std::printf("\n=============================================\n");
   std::printf("  %d verificacoes, %d falha(s)\n", g_total, g_falhas);
   std::printf("=============================================\n");
   return g_falhas == 0 ? 0 : 1;
  }
