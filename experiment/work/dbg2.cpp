#include <bits/stdc++.h>
#define private public
#define class struct
#include "../src/search.h"
using namespace LARK_NS;
static int diff(const i16* a, const i16* b){int d=0; for(int i=0;i<nnue::L1;++i) d+=a[i]!=b[i]; return d;}
int main(){
  static nnue::Evaluator fresh, inc; Rng rng(42); static Position line[MAX_PLY+4];
  for (int g=0; g<400; ++g){ line[0].set_fen(g % 2 ? START_FEN : "r3k2r/pPppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPpP/R3K2R w KQkq - 0 1");
   // was the cache consistent before the reset?
   for(int s=0;s<2;++s)for(int mi=0;mi<2;++mi)for(int b=0;b<nnue::KING_BUCKETS;++b){ auto&c=inc.cache_[s][mi][b]; alignas(64) i16 h[nnue::L1]; memcpy(h,nnue::weights().feature_bias,sizeof(h)); nnue::View v{(s?56:0)^(mi?7:0),b}; for(int pc=0;pc<12;++pc)for(u64 x=c.pieces[pc];x;){const i16*r=nnue::row(s,v,pc,pop_lsb(x)); for(int i=0;i<nnue::L1;++i)h[i]=i16(h[i]+r[i]);} int d=diff(h,c.half.v); if(d){int n=0; for(u64 x:c.pieces)n+=popcount(x); printf("game %d cache side %d mirror %d bucket %d inconsistent: %d values, %d pieces\n",g,s,mi,b,d,n); return 1;}}
   inc.reset(line[0]);
   for (int ply=0; ply<150; ++ply){ auto l=legal_moves(line[ply]); if(!l.size)break; Move m=l[int(rng.below(u32(l.size)))]; line[ply+1]=line[ply]; line[ply+1].make(m, inc.push(ply+1)); if (rng.below(3)) continue; static u64 old[12]; if(g==20) memcpy(old,inc.cache_[1][1][1].pieces,sizeof(old)); inc.evaluate(line,ply+1); if(g==20){ auto&c=inc.cache_[1][1][1]; alignas(64) i16 h[nnue::L1]; memcpy(h,nnue::weights().feature_bias,sizeof(h)); nnue::View v{63,1}; for(int pc=0;pc<12;++pc)for(u64 x=c.pieces[pc];x;){const i16*r=nnue::row(1,v,pc,pop_lsb(x)); for(int i=0;i<nnue::L1;++i)h[i]=i16(h[i]+r[i]);} int d=diff(h,c.half.v); if(d){ int a=0,b=0; for(int pc=0;pc<12;++pc){a+=popcount(c.pieces[pc]&~old[pc]); b+=popcount(old[pc]&~c.pieces[pc]);} printf("broke at ply %d adds %d subs %d values %d (0: %d vs %d) fen %s\n",ply+1,a,b,d,h[0],c.half.v[0],line[ply+1].fen().c_str()); return 1; } } }}
  puts("cache always consistent");
}
