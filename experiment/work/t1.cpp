#include "../src/movegen.h"
using namespace LARK_NS;
int main(){
  struct T{const char*f; std::vector<u64> n;};
  std::vector<T> v={{START_FEN,{20,400,8902,197281,4865609,119060324}},
  {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",{48,2039,97862,4085603,193690690}},
  {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",{14,191,2812,43238,674624,11030083}},
  {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",{6,264,9467,422333,15833292}},
  {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",{44,1486,62379,2103487,89941194}}};
  u64 tot=0; i64 t0=now_us();
  for(auto&t:v){Position p; if(!p.set_fen(t.f)){puts("badfen");return 1;} for(size_t d=1;d<=t.n.size();++d){u64 n=perft(p,d); tot+=n; if(n!=t.n[d-1]) printf("BAD d%zu %llu want %llu %s\n",d,(unsigned long long)n,(unsigned long long)t.n[d-1],t.f);} }
  double s=(now_us()-t0)/1e6; printf("nodes %llu %.2fs %.1f Mnps\n",(unsigned long long)tot,s,tot/s/1e6);
  Rng r(1); u64 checks=0;
  for(int g=0;g<300;++g){Position p; p.set_fen(START_FEN); for(int i=0;i<200;++i){auto l=legal_moves(p); if(!l.size||p.rule50>99)break; if(!p.consistent()){printf("INCONSISTENT %s\n",p.fen().c_str());return 1;} if(i%4==0){ std::vector<char> in(65536,0); for(auto m:l) in[m.raw]=1; for(int x=1;x<65536;++x){ if(p.is_legal(Move(u16(x)))!=bool(in[x])){printf("LEGAL MISMATCH %s flag %d %s\n",Move(u16(x)).uci().c_str(),Move(u16(x)).flag(),p.fen().c_str());return 1;}} checks++;} Position q; q.set_fen(p.fen()); if(q.key!=p.key){printf("FENKEY %s\n",p.fen().c_str());return 1;} p.make(l[r.below(l.size)]);}}
  printf("ok %llu\n",(unsigned long long)checks);
}
