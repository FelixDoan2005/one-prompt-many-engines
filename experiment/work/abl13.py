MK="        keys_[root_key_ + ply + 1] = pos_[ply + 1].key;\n        ++nodes;\n    }\n\n    void make_null"
MKN="""        keys_[root_key_ + ply + 1] = pos_[ply + 1].key;
        ++nodes;
        const Position& q = pos_[ply + 1];
        const Histories& h = *hist;
        __builtin_prefetch(&h.corr_pawn[q.stm][q.pawn_key % CORR_SIZE]);
        __builtin_prefetch(&h.corr_minor[q.stm][q.minor_key % CORR_SIZE]);
        __builtin_prefetch(&h.corr_non_pawn[q.stm][WHITE][q.non_pawn_key[WHITE] % CORR_SIZE]);
        __builtin_prefetch(&h.corr_non_pawn[q.stm][BLACK][q.non_pawn_key[BLACK] % CORR_SIZE]);
        __builtin_prefetch(&(*(ss - 1)->corr)[piece_to >> 6][piece_to & 63]);
    }

    void make_null"""
TT="        const bool tt_noisy = tte.move && tte.move.is_noisy();\n"
TTN=TT+"""        if (tte.move && !tt_noisy) {
            const int pc = pos.board[tte.move.from()], to = tte.move.to();
            __builtin_prefetch(&(*(ss - 1)->cont)[pc][to]);
            __builtin_prefetch(&(*(ss - 2)->cont)[pc][to]);
            __builtin_prefetch(&hist->pawn_table(pos)[pc][to]);
            __builtin_prefetch(&hist->quiet[us][0][tte.move.from_to()]);
        }
"""
VARIANTS={"base":[], "pc":[("search.h",MK,MKN)], "ph":[("search.h",TT,TTN)], "pch":[("search.h",MK,MKN),("search.h",TT,TTN)]}
