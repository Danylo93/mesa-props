//+------------------------------------------------------------------+
//| mql5_shim.h - pedaço da API do MetaTrader 5 suficiente para       |
//| compilar e RODAR o Headshot_EA.mq5 fora do terminal, com g++.     |
//| Não é o MetaTrader: é um mercado e uma corretora de mentira,      |
//| feitos para testar a lógica do robô.                              |
//+------------------------------------------------------------------+
#pragma once
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

//================ tipos básicos ====================================
typedef long long        datetime;
// 'ulong' ja vem de <sys/types.h> no glibc (unsigned long, 64 bits como no MQL5)
typedef unsigned int     color;
typedef std::string      string;

#define clrLimeGreen ((color)0x32CD32)
#define clrRed       ((color)0x0000FF)

#define EMPTY_VALUE   DBL_MAX
#define INVALID_HANDLE (-1)

enum ENUM_TIMEFRAMES { PERIOD_CURRENT = 0, PERIOD_M1 = 1, PERIOD_M5 = 5,
                       PERIOD_M15 = 15, PERIOD_H1 = 16385, PERIOD_H4 = 16388,
                       PERIOD_D1 = 16408 };

enum ENUM_ORDER_TYPE { ORDER_TYPE_BUY = 0, ORDER_TYPE_SELL = 1 };

#define POSITION_TYPE_BUY   0
#define POSITION_TYPE_SELL  1

#define POSITION_SYMBOL     1
#define POSITION_MAGIC      2
#define POSITION_TYPE       3
#define POSITION_PRICE_OPEN 4
#define POSITION_SL         5
#define POSITION_TP         6
#define POSITION_VOLUME     7

#define SYMBOL_BID                 10
#define SYMBOL_ASK                 11
#define SYMBOL_VOLUME_STEP         12
#define SYMBOL_VOLUME_MIN          13
#define SYMBOL_VOLUME_MAX          14
#define SYMBOL_TRADE_STOPS_LEVEL   15
#define SYMBOL_TRADE_FREEZE_LEVEL  16

#define ACCOUNT_BALANCE  20
#define ACCOUNT_EQUITY   21
#define ACCOUNT_MARGIN_FREE  22
#define ACCOUNT_MARGIN_LEVEL 23
#define ACCOUNT_MARGIN_SO_CALL 24
#define ACCOUNT_MARGIN_SO_SO   25
#define ACCOUNT_LEVERAGE       26
#define ACCOUNT_MARGIN_SO_MODE 27
#define ACCOUNT_STOPOUT_MODE_PERCENT 0
#define ACCOUNT_STOPOUT_MODE_MONEY   1
#define SYMBOL_MARGIN_INITIAL  60
#define SYMBOL_TRADE_CALC_MODE 61
#define SYMBOL_SESSION_DEALS   62

#define TRADE_RETCODE_DONE     10009
#define TRADE_RETCODE_PLACED   10008
#define TRADE_RETCODE_INVALID_STOPS 10016
#define TRADE_RETCODE_NO_MONEY 10019

#define INIT_SUCCEEDED            0
#define INIT_FAILED               1
#define INIT_PARAMETERS_INCORRECT 2

//================ matemática =======================================
inline double MathMax(double a, double b)  { return a > b ? a : b; }
inline double MathMin(double a, double b)  { return a < b ? a : b; }
inline double MathAbs(double a)            { return std::fabs(a); }
inline double MathFloor(double a)          { return std::floor(a); }
inline double MathCeil(double a)           { return std::ceil(a); }
inline double MathLog10(double a)          { return std::log10(a); }

inline double NormalizeDouble(double v, int digits)
  {
   double f = std::pow(10.0, digits);
   return std::floor(v * f + (v >= 0 ? 0.5 : -0.5)) / f;
  }

inline string DoubleToString(double v, int digits)
  {
   std::ostringstream o; o << std::fixed << std::setprecision(digits) << v;
   return o.str();
  }

//================ estado do mundo simulado =========================
struct ShimBar { datetime t; double o, h, l, c; };

struct ShimPos
  {
   ulong  ticket;
   long   type;
   double volume, open, sl, tp;
   string symbol;
   ulong  magic;
  };

struct ShimEvent          // o que o robô fez, para as asserções
  {
   string kind;           // "open" | "close" | "modify" | "sltp"
   long   type;
   double volume, price, sl, tp;
   ulong  ticket;
   datetime bar;
  };

struct Shim
  {
   // mercado
   std::vector<ShimBar> bars;          // cronológico; bars.back() = candle 0
   std::vector<double>  atr;           // alinhado com bars
   std::vector<double>  linha, compra, venda;   // buffers do "Headshot"
   std::vector<double>  bufExtra[8];   // para simular setas em outros indices
   int    periodSeconds = 300;
   double bid = 0.0, ask = 0.0, spread = 0.0;
   int    barsCalculadas = -1;         // -1 = pronto; >=0 força "não pronto"

   // símbolo
   int    digits = 2;
   double point  = 0.01;
   double volStep = 0.01, volMin = 0.01, volMax = 100.0;
   double contrato = 100.0;            // lucro = (fecha-abre)*lote*contrato
   long   stopsLevel = 0, freezeLevel = 0;

   // conta
   double balance = 10000.0, equity = 10000.0;
   double margemLivre   = 10000.0;   // ACCOUNT_MARGIN_FREE
   double margemNivel   = 0.0;       // ACCOUNT_MARGIN_LEVEL
   double soCall = 100.0, soSo = 50.0;
   long   alavancagem = 100, soModo = 0;
   double margemInicialSimbolo = 0.0;
   long   calcMode = 0;
   double margemPorLote = 0.0;       // 0 = OrderCalcMargin falha (como MT5 faz)

   // corretora
   std::vector<ShimPos> pos;
   int    selecionada = -1;
   ulong  proxTicket  = 1;
   int    atrPeriodoPedido = 0;
   int    paramsIndicador  = -1;   // quantos parametros extras o iCustom recebeu
   string nomeIndicadorPedido;
   bool   recusarOrdens = false;       // simula recusa de ordem nova
   bool   recusarModificacao = false;  // simula recusa do PositionModify

   int    ultimoRetcode = 0;

   // registros
   std::vector<ShimEvent> eventos;
   std::vector<string>    logs;

   void reset()
     {
      bars.clear(); atr.clear(); linha.clear(); compra.clear(); venda.clear();
      for(int k = 0; k < 8; k++) bufExtra[k].clear();
      pos.clear(); eventos.clear(); logs.clear();
      selecionada = -1; proxTicket = 1; barsCalculadas = -1;
      balance = equity = 10000.0; recusarOrdens = false; ultimoRetcode = 0;
      margemLivre = 10000.0; margemPorLote = 0.0; margemNivel = 0.0;
      soCall = 100.0; soSo = 50.0; alavancagem = 100; soModo = 0;
      margemInicialSimbolo = 0.0; calcMode = 0;
      recusarModificacao = false;
      stopsLevel = freezeLevel = 0; spread = 0.0;
      periodSeconds = 300; digits = 2; point = 0.01;
      volStep = 0.01; volMin = 0.01; volMax = 100.0; contrato = 100.0;
      bid = ask = 0.0; atrPeriodoPedido = 0; nomeIndicadorPedido = ""; paramsIndicador = -1;
     }

   int  idx(int shift) const { return (int)bars.size() - 1 - shift; }   // série -> cronológico
   const ShimBar &bar(int shift) const
     {
      int i = idx(shift);
      if(i < 0 || i >= (int)bars.size())
        {
         std::printf("    XX SHIM: candle %d fora do historico (%d candles)\n",
                     shift, (int)bars.size());
         std::abort();
        }
      return bars[i];
     }

   int contar(const string &kind) const
     {
      int n = 0;
      for(size_t i = 0; i < eventos.size(); i++) if(eventos[i].kind == kind) n++;
      return n;
     }
   const ShimEvent *primeiro(const string &kind) const
     {
      for(size_t i = 0; i < eventos.size(); i++) if(eventos[i].kind == kind) return &eventos[i];
      return 0;
     }
   const ShimEvent *ultimo(const string &kind) const
     {
      for(int i = (int)eventos.size() - 1; i >= 0; i--) if(eventos[i].kind == kind) return &eventos[i];
      return 0;
     }
  };

extern Shim g_shim;
extern bool g_verbose;

//================ Print ============================================
inline void _cat(std::ostringstream &o) { (void)o; }
template <class T, class... R> void _cat(std::ostringstream &o, T v, R... r)
  { o << v; _cat(o, r...); }
template <class... A> void Print(A... a)
  {
   std::ostringstream o; _cat(o, a...);
   g_shim.logs.push_back(o.str());
   if(g_verbose) std::printf("      [log] %s\n", o.str().c_str());
  }

//================ símbolo / conta ==================================
#define _Symbol  string("TESTE")
#define _Period  PERIOD_M5
#define _Point   (g_shim.point)
#define _Digits  (g_shim.digits)

inline int PeriodSeconds(ENUM_TIMEFRAMES tf) { (void)tf; return g_shim.periodSeconds; }

inline double SymbolInfoDouble(const string &s, int prop)
  {
   (void)s;
   switch(prop)
     {
      case SYMBOL_BID:         return g_shim.bid;
      case SYMBOL_ASK:         return g_shim.ask;
      case SYMBOL_VOLUME_STEP: return g_shim.volStep;
      case SYMBOL_VOLUME_MIN:  return g_shim.volMin;
      case SYMBOL_VOLUME_MAX:  return g_shim.volMax;
      case SYMBOL_MARGIN_INITIAL: return g_shim.margemInicialSimbolo;
     }
   return 0.0;
  }

inline long SymbolInfoInteger(const string &s, int prop)
  {
   (void)s;
   switch(prop)
     {
      case SYMBOL_TRADE_STOPS_LEVEL:  return g_shim.stopsLevel;
      case SYMBOL_TRADE_FREEZE_LEVEL: return g_shim.freezeLevel;
      case SYMBOL_TRADE_CALC_MODE:    return g_shim.calcMode;
     }
   return 0;
  }

inline string IntegerToString(long v)
  {
   char b[32]; std::snprintf(b, sizeof(b), "%lld", (long long)v); return string(b);
  }

inline int StringFind(const string &s, const string &sub, int start = 0)
  {
   size_t r = s.find(sub, (size_t)start);
   return (r == string::npos) ? -1 : (int)r;
  }

inline double AccountInfoDouble(int prop)
  {
   if(prop == ACCOUNT_BALANCE) return g_shim.balance;
   if(prop == ACCOUNT_EQUITY)  return g_shim.equity;
   if(prop == ACCOUNT_MARGIN_FREE)  return g_shim.margemLivre;
   if(prop == ACCOUNT_MARGIN_LEVEL) return g_shim.margemNivel;
   if(prop == ACCOUNT_MARGIN_SO_CALL) return g_shim.soCall;
   if(prop == ACCOUNT_MARGIN_SO_SO)   return g_shim.soSo;
   return 0.0;
  }

inline long AccountInfoInteger(int prop)
  {
   if(prop == ACCOUNT_LEVERAGE)       return g_shim.alavancagem;
   if(prop == ACCOUNT_MARGIN_SO_MODE) return g_shim.soModo;
   return 0;
  }

inline bool OrderCalcMargin(ENUM_ORDER_TYPE type, const string &s, double vol,
                            double preco, double &margem)
  {
   (void)type; (void)s; (void)preco;
   if(g_shim.margemPorLote <= 0.0) return false;   // corretora nao informou
   margem = vol * g_shim.margemPorLote;
   return true;
  }

inline bool OrderCalcProfit(ENUM_ORDER_TYPE type, const string &s, double vol,
                            double abre, double fecha, double &lucro)
  {
   (void)s;
   double d = (type == ORDER_TYPE_BUY) ? (fecha - abre) : (abre - fecha);
   lucro = d * vol * g_shim.contrato;
   return true;
  }

//================ séries de preço ==================================
inline int    Bars(const string &s, ENUM_TIMEFRAMES tf) { (void)s; (void)tf; return (int)g_shim.bars.size(); }
inline double iHigh (const string &s, ENUM_TIMEFRAMES tf, int sh) { (void)s; (void)tf; return g_shim.bar(sh).h; }
inline double iLow  (const string &s, ENUM_TIMEFRAMES tf, int sh) { (void)s; (void)tf; return g_shim.bar(sh).l; }
inline double iClose(const string &s, ENUM_TIMEFRAMES tf, int sh) { (void)s; (void)tf; return g_shim.bar(sh).c; }
inline datetime iTime(const string &s, ENUM_TIMEFRAMES tf, int sh) { (void)s; (void)tf; return g_shim.bar(sh).t; }

//================ indicadores ======================================
#define HANDLE_HS  101
#define HANDLE_ATR 102

template <class... A>
int iCustom(const string &s, ENUM_TIMEFRAMES tf, const string &nome, A... a)
  {
   (void)s; (void)tf;
   g_shim.nomeIndicadorPedido = nome;
   g_shim.paramsIndicador = (int)sizeof...(A);
   return (nome == "Headshot") ? HANDLE_HS : INVALID_HANDLE;
  }

inline int iATR(const string &s, ENUM_TIMEFRAMES tf, int periodo)
  {
   (void)s; (void)tf;
   g_shim.atrPeriodoPedido = periodo;
   return (periodo >= 1) ? HANDLE_ATR : INVALID_HANDLE;
  }

inline int BarsCalculated(int h)
  {
   (void)h;
   return (g_shim.barsCalculadas >= 0) ? g_shim.barsCalculadas : (int)g_shim.bars.size();
  }

inline void IndicatorRelease(int h) { (void)h; }

inline int CopyBuffer(int handle, int buf, int inicio, int qtd, double *destino)
  {
   const std::vector<double> *src = 0;
   if(handle == HANDLE_ATR && buf == 0) src = &g_shim.atr;
   else if(handle == HANDLE_HS)
     {
      if(buf >= 0 && buf < 8 && !g_shim.bufExtra[buf].empty()) src = &g_shim.bufExtra[buf];
      else if(buf == 0) src = &g_shim.linha;
      else if(buf == 2) src = &g_shim.compra;
      else if(buf == 3) src = &g_shim.venda;
     }
   if(!src) return -1;
   int n = (int)src->size();
   // MQL5: array que nao e serie recebe em ordem direta, indice 0 = mais antigo.
   // O elemento k corresponde ao shift (inicio + qtd - 1 - k).
   for(int k = 0; k < qtd; k++)
     {
      int shift = inicio + qtd - 1 - k;
      int j = n - 1 - shift;
      if(j < 0 || j >= n) return -1;
      destino[k] = (*src)[j];
     }
   return qtd;
  }

//================ posições =========================================
inline int PositionsTotal() { return (int)g_shim.pos.size(); }

inline ulong PositionGetTicket(int i)
  {
   if(i < 0 || i >= (int)g_shim.pos.size()) { g_shim.selecionada = -1; return 0; }
   g_shim.selecionada = i;
   return g_shim.pos[i].ticket;
  }

inline double PositionGetDouble(int prop)
  {
   if(g_shim.selecionada < 0) return 0.0;
   const ShimPos &p = g_shim.pos[g_shim.selecionada];
   switch(prop)
     {
      case POSITION_PRICE_OPEN: return p.open;
      case POSITION_SL:         return p.sl;
      case POSITION_TP:         return p.tp;
      case POSITION_VOLUME:     return p.volume;
     }
   return 0.0;
  }

inline long PositionGetInteger(int prop)
  {
   if(g_shim.selecionada < 0) return 0;
   const ShimPos &p = g_shim.pos[g_shim.selecionada];
   if(prop == POSITION_TYPE)  return p.type;
   if(prop == POSITION_MAGIC) return (long)p.magic;
   return 0;
  }

inline string PositionGetString(int prop)
  {
   if(g_shim.selecionada < 0) return string("");
   if(prop == POSITION_SYMBOL) return g_shim.pos[g_shim.selecionada].symbol;
   return string("");
  }

//================ CTrade ===========================================
class CTrade
  {
public:
   ulong m_magic = 0;
   ulong m_dev   = 0;

   void SetExpertMagicNumber(ulong m) { m_magic = m; }
   void SetDeviationInPoints(ulong d) { m_dev = d; }
   void SetTypeFillingBySymbol(const string &s) { (void)s; }

   int    ResultRetcode() { return g_shim.ultimoRetcode; }
   string ResultRetcodeDescription()
     {
      switch(g_shim.ultimoRetcode)
        {
         case TRADE_RETCODE_DONE:          return "Done";
         case TRADE_RETCODE_PLACED:        return "Placed";
         case TRADE_RETCODE_INVALID_STOPS: return "Invalid stops";
         case TRADE_RETCODE_NO_MONEY:      return "No money";
        }
      return "Erro";
     }

   bool Buy (double vol, const string &s, double price, double sl, double tp, const string &c)
     { return abrir(POSITION_TYPE_BUY, vol, s, price, sl, tp, c); }
   bool Sell(double vol, const string &s, double price, double sl, double tp, const string &c)
     { return abrir(POSITION_TYPE_SELL, vol, s, price, sl, tp, c); }

   bool PositionClose(ulong ticket, ulong dev = 0)
     {
      (void)dev;
      for(size_t i = 0; i < g_shim.pos.size(); i++)
         if(g_shim.pos[i].ticket == ticket)
           {
            double preco = (g_shim.pos[i].type == POSITION_TYPE_BUY) ? g_shim.bid : g_shim.ask;
            ShimEvent e; e.kind = "close"; e.type = g_shim.pos[i].type;
            e.volume = g_shim.pos[i].volume; e.price = preco;
            e.sl = g_shim.pos[i].sl; e.tp = g_shim.pos[i].tp;
            e.ticket = ticket; e.bar = g_shim.bars.empty() ? 0 : g_shim.bar(0).t;
            g_shim.eventos.push_back(e);
            g_shim.pos.erase(g_shim.pos.begin() + i);
            g_shim.selecionada = -1;
            g_shim.ultimoRetcode = TRADE_RETCODE_DONE;
            return true;
           }
      g_shim.ultimoRetcode = TRADE_RETCODE_INVALID_STOPS;
      return false;
     }

   bool PositionModify(ulong ticket, double sl, double tp)
     {
      if(g_shim.recusarModificacao)
        { g_shim.ultimoRetcode = TRADE_RETCODE_INVALID_STOPS; return false; }
      for(size_t i = 0; i < g_shim.pos.size(); i++)
         if(g_shim.pos[i].ticket == ticket)
           {
            double minDist = (double)MathMax((double)g_shim.stopsLevel,
                                             (double)g_shim.freezeLevel) * g_shim.point;
            double ref = (g_shim.pos[i].type == POSITION_TYPE_BUY) ? g_shim.bid : g_shim.ask;
            if(MathAbs(ref - sl) < minDist)       // corretora recusa stop colado
              { g_shim.ultimoRetcode = TRADE_RETCODE_INVALID_STOPS; return false; }
            g_shim.pos[i].sl = sl; g_shim.pos[i].tp = tp;
            ShimEvent e; e.kind = "modify"; e.type = g_shim.pos[i].type;
            e.volume = g_shim.pos[i].volume; e.price = ref; e.sl = sl; e.tp = tp;
            e.ticket = ticket; e.bar = g_shim.bars.empty() ? 0 : g_shim.bar(0).t;
            g_shim.eventos.push_back(e);
            g_shim.ultimoRetcode = TRADE_RETCODE_DONE;
            return true;
           }
      g_shim.ultimoRetcode = TRADE_RETCODE_INVALID_STOPS;
      return false;
     }

private:
   bool abrir(long tipo, double vol, const string &s, double price,
              double sl, double tp, const string &c)
     {
      (void)price; (void)c;
      if(g_shim.recusarOrdens)
        { g_shim.ultimoRetcode = TRADE_RETCODE_NO_MONEY; return false; }

      double entrada = (tipo == POSITION_TYPE_BUY) ? g_shim.ask : g_shim.bid;
      double minDist = (double)g_shim.stopsLevel * g_shim.point;
      if(minDist > 0 && (MathAbs(entrada - sl) < minDist || MathAbs(tp - entrada) < minDist))
        { g_shim.ultimoRetcode = TRADE_RETCODE_INVALID_STOPS; return false; }

      ShimPos p;
      p.ticket = g_shim.proxTicket++; p.type = tipo; p.volume = vol;
      p.open = entrada; p.sl = sl; p.tp = tp; p.symbol = s; p.magic = m_magic;
      g_shim.pos.push_back(p);

      ShimEvent e; e.kind = "open"; e.type = tipo; e.volume = vol; e.price = entrada;
      e.sl = sl; e.tp = tp; e.ticket = p.ticket;
      e.bar = g_shim.bars.empty() ? 0 : g_shim.bar(0).t;
      g_shim.eventos.push_back(e);

      g_shim.ultimoRetcode = TRADE_RETCODE_DONE;
      return true;
     }
  };
