import re, shutil, subprocess, os
root=os.getcwd().replace("\\","/")
shutil.rmtree("work/var/stats",ignore_errors=True); shutil.copytree("src","work/var/stats/src")
p="work/var/stats/src/search.h"; s=open(p,encoding="utf-8").read()
def r(a,b,n=1):
    global s
    assert s.count(a)==n,(a,s.count(a)); s=s.replace(a,b)
r("namespace LARK_NS {\n","inline unsigned long long CNT[64];\n#define C(i) (++CNT[i])\n#define CA(i,x) (CNT[i]+=(x))\nnamespace LARK_NS {\n")
r("        const Move excluded = ss->excluded;\n        const u64 tt_key","        C(0); if (cut_node) C(1); if (in_check) C(2); if (PV_NODE) C(3);\n        const Move excluded = ss->excluded;\n        const u64 tt_key")
r("        const bool tt_noisy = tte.move && tte.move.is_noisy();\n","        const bool tt_noisy = tte.move && tte.move.is_noisy();\n        if (tte.hit) C(4); if (tte.move) C(5); if (cut_node && !tte.move) C(6);\n")
r("                return beta + (eval - beta) * param::blend_rfp / 192;","                { C(7); return beta + (eval - beta) * param::blend_rfp / 192; }")
r("                make_null(ply, ss);\n","                C(8);\n                make_null(ply, ss);\n")
r("                if (s >= beta && !is_mate(s)) {\n                    if (nmp_min_ply_","                if (s >= beta && !is_mate(s)) { C(9);\n                    if (nmp_min_ply_")
r("            const int need = pc_beta - ss->static_eval;\n","            const int need = pc_beta - ss->static_eval; C(10);\n")
r("                if (s >= pc_beta) {\n","                if (s >= pc_beta) { C(11);\n")
r("                ss->excluded = m;\n","                ss->excluded = m; C(12);\n")
r("                    extension = 1;\n","                    extension = 1; C(13);\n")
r("                } else if (s >= beta && !is_mate(s)) {\n                    return s;","                } else if (s >= beta && !is_mate(s)) {\n                    C(14); return s;")
r("extension = 2 + (quiet && s < s_beta - param::sing_triple);","{ C(15); extension = 2 + (quiet && s < s_beta - param::sing_triple); if (extension == 3) C(16); }")
r("                score = -search<NON_PV>(-alpha - 1, -alpha, reduced, ply + 1, true);\n","                score = -search<NON_PV>(-alpha - 1, -alpha, reduced, ply + 1, true); C(17); CA(18, ss->reduction); if (score > alpha) { C(19); if (reduced < new_depth) C(20); }\n")
r("                    if (reduced < new_depth) score = -search<NON_PV>(-alpha - 1, -alpha, new_depth, ply + 1, !cut_node);","                    if (reduced < new_depth) { C(21); score = -search<NON_PV>(-alpha - 1, -alpha, new_depth, ply + 1, !cut_node); if (score > alpha) C(22); }")
r("                    if (score >= beta) {\n                        ss->cutoffs","                    if (score >= beta) { C(23); if (moves == 1) C(24); if (moves <= 3) C(25); CA(26, moves); if (m == tte.move) C(27); if (quiet) C(28); if (depth <= 3) { C(29); if (moves == 1) C(30); }\n                        ss->cutoffs")
r("        if (!moves) return excluded ? alpha : in_check ? -SCORE_MATE + ply : SCORE_DRAW;\n","        if (!moves) return excluded ? alpha : in_check ? -SCORE_MATE + ply : SCORE_DRAW;\n        if (best < beta) { C(31); CA(32, moves); if (cut_node) C(33); }\n")
r("        const Position& pos = pos_[ply];\n        Stack* const ss = &stack_[std::size_t(ply + BEFORE)];\n        const bool in_check = ss->in_check = pos.in_check();\n\n        pv_len_[ply] = 0;\n        if (nodes >= next_poll_) poll();\n        if (stopped_) return 0;\n        if constexpr (PV_NODE) sel_depth_ = std::max(sel_depth_, ply + 1);\n\n        if (drawn(ply)) return draw_score(ply);","        const Position& pos = pos_[ply]; C(40);\n        Stack* const ss = &stack_[std::size_t(ply + BEFORE)];\n        const bool in_check = ss->in_check = pos.in_check(); if (in_check) C(41);\n\n        pv_len_[ply] = 0;\n        if (nodes >= next_poll_) poll();\n        if (stopped_) return 0;\n        if constexpr (PV_NODE) sel_depth_ = std::max(sel_depth_, ply + 1);\n\n        if (drawn(ply)) return draw_score(ply);")
r("            if (best >= beta) {\n                if (!is_mate(best)","            if (best >= beta) { C(42);\n                if (!is_mate(best)")
r("                    if (score >= beta) break;\n                    alpha = score;","                    if (score >= beta) { C(43); if (moves == 1) C(44); break; }\n                    alpha = score;")
open(p,"w",encoding="utf-8").write(s)
open("work/var/stats/main.cpp","w").write('''#include "src/uci.h"
#include <cstdio>
int main(int c, char** v) { const int r = LARK_NS::engine_main(c, v);
 const char* n[64]={}; n[0]="main nodes";n[1]="cut nodes";n[2]="in check";n[3]="pv";n[4]="tt hit";n[5]="tt move";n[6]="cut without tt move";n[7]="rfp cut";n[8]="null tried";n[9]="null ok";n[10]="probcut tried";n[11]="probcut ok";n[12]="singular tried";n[13]="extended";n[14]="multicut";n[15]="double+";n[16]="triple";n[17]="lmr searches";n[18]="lmr plies removed";n[19]="lmr fail high";n[20]="..and reduced";n[21]="re-searched";n[22]="re-search confirmed";n[23]="beta cutoffs";n[24]="on first move";n[25]="within 3";n[26]="sum of cutoff index";n[27]="by tt move";n[28]="by quiet";n[29]="cutoffs depth<=3";n[30]="..first move";n[31]="fail low nodes";n[32]="moves at fail low";n[33]="fail low at cut node";n[40]="qs nodes";n[41]="qs in check";n[42]="qs stand pat";n[43]="qs cutoffs";n[44]="..first move";
 for (int i=0;i<64;++i) if (n[i]) std::printf("%-24s %llu\\n",n[i],CNT[i]); return r; }''')
F=f'g++ -std=c++20 -O3 -march=native -DLARK_PEXT -DNDEBUG -static'.split()+[f'-DLARK_NET_CONFIG="{root}/work/nets/v4.h"','-DLARK_NET_FILE="work/nets/v4.nnue"',"work/var/stats/main.cpp","src/net_data.cpp","-o","work/bin/stats.exe"]
x=subprocess.run(F,capture_output=True,text=True); print(x.stderr[-1500:])
