#include <bits/stdc++.h>
#define private public
#define class struct
#include "../src/search.h"
#undef private
using namespace LARK_NS;
int main(){
  static nnue::Evaluator fresh, inc; Rng rng(42); static Position line[MAX_PLY+4];
  for (int g=0; g<400; ++g){ line[0].set_fen(g % 2 ? START_FEN : "r3k2r/pPppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPpP/R3K2R w KQkq - 0 1"); inc.reset(line[0]);
   for (int ply=0; ply<150; ++ply){ auto l=legal_moves(line[ply]); if(!l.size)break; Move m=l[int(rng.below(u32(l.size)))]; line[ply+1]=line[ply]; line[ply+1].make(m, inc.push(ply+1)); bool skip=rng.below(3); if(g==20) { auto va=nnue::view_of(1,line[ply].king(1)), vb=nnue::view_of(1,line[ply+1].king(1)); printf("ply %d %s eval %d view %d/%d -> %d/%d dirty subs %d (%d@%d) adds %d (%d@%d) ready %d\n",ply+1,m.uci().c_str(),!skip,va.flip,va.bucket,vb.flip,vb.bucket,inc.frames_[ply+1].dirty.subs,inc.frames_[ply+1].dirty.sub[0].pc,inc.frames_[ply+1].dirty.sub[0].sq,inc.frames_[ply+1].dirty.adds,inc.frames_[ply+1].dirty.add[0].pc,inc.frames_[ply+1].dirty.add[0].sq,inc.frames_[ply].ready[1]); } if (skip) continue; fresh.clear_cache(); fresh.reset(line[ply+1]); int a=inc.evaluate(line,ply+1), b=fresh.evaluate(&line[ply+1],0);
     for(int s=0;s<2;++s){ int d=0, first=-1; for(int i=0;i<nnue::L1;++i) if(inc.frames_[ply+1].half[s].v[i]!=fresh.frames_[0].half[s].v[i]){ if(first<0) first=i; ++d;} if(d){ printf("game %d ply %d side %d diff %d first %d move %s\n",g,ply,s,d,first,m.uci().c_str()); auto v=nnue::view_of(s,line[ply+1].king(s)); printf("view flip %d bucket %d a %d b %d\n",v.flip,v.bucket,a,b); return 1; } }
     if(a!=b){ printf("eval differs, acc same %d %d again %d %d\n",a,b,inc.evaluate(line,ply+1),fresh.evaluate(&line[ply+1],0)); int mx=0; for(int s=0;s<2;++s)for(int i=0;i<nnue::L1;++i) mx=std::max(mx,abs(fresh.frames_[0].half[s].v[i])); printf("max %d\n",mx); return 1; }
   }}
  puts("same");
}
