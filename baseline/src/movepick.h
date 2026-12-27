// Staged move ordering: hash move, good captures, killer, quiets, bad captures.
#pragma once

#include "history.h"
#include "movegen.h"
#include "params.h"

namespace LARK_NS {

class MovePicker {
    enum Stage : int { HASH, GEN_NOISY_STAGE, GOOD_NOISY, KILLER, GEN_QUIET_STAGE, QUIETS, BAD_NOISY, DONE };

    const Position& pos_;
    Histories& hist_;
    const PieceTo* const* cont_;
    Move hash_, killer_;
    int stage_ = HASH;
    bool noisy_only_;
    int see_margin_;
    int cur_ = 0, end_ = 0, bad_ = 0;
    MoveList list_;
    int score_[MAX_MOVES];
    Move bad_moves_[MAX_MOVES];

    Move take_best() {
        int best = cur_;
        for (int i = cur_ + 1; i < end_; ++i)
            if (score_[i] > score_[best]) best = i;
        std::swap(score_[best], score_[cur_]);
        std::swap(list_.moves[best], list_.moves[cur_]);
        return list_.moves[cur_++];
    }

    void score_noisy() {
        for (int i = cur_; i < end_; ++i) {
            const Move m = list_.moves[i];
            int s = 0;
            if (m.is_capture()) s += 16 * SEE_VALUE[pos_.captured_type(m)] + hist_.capture_entry(pos_, m) / 2;
            if (m.is_promo()) s += m.promo() == QUEEN ? 14000 : -20000;
            score_[i] = s;
        }
    }

    void score_quiets() {
        const int us = pos_.stm, them = us ^ 1;
        const u64 occupied = pos_.occ();
        // Squares where a piece would be attacked by something cheaper.
        u64 cheap[6]{};
        cheap[KNIGHT] = cheap[BISHOP] = pawn_attacks_bb(them, pos_.pieces(them, PAWN));
        u64 minors = cheap[KNIGHT];
        for (u64 b = pos_.pieces(them, KNIGHT); b;) minors |= ATT.knight[pop_lsb(b)];
        for (u64 b = pos_.pieces(them, BISHOP); b;) minors |= bishop_attacks(pop_lsb(b), occupied);
        cheap[ROOK] = minors;
        for (u64 b = pos_.pieces(them, ROOK); b;) minors |= rook_attacks(pop_lsb(b), occupied);
        cheap[QUEEN] = minors;

        const Position::CheckInfo checks = pos_.check_info();
        const PieceTo& pawn = hist_.pawn_table(pos_);

        for (int i = cur_; i < end_; ++i) {
            const Move m = list_.moves[i];
            const int pc = pos_.board[m.from()], to = m.to(), type = type_of(pc);
            int s = 2 * hist_.quiet_entry(pos_, m) + 2 * pawn[pc][to];
            s += 2 * (*cont_[0])[pc][to] + (*cont_[1])[pc][to] + (*cont_[3])[pc][to] + (*cont_[2])[pc][to] / 3 +
                 (*cont_[5])[pc][to] / 2;
            if (type != PAWN && type != KING) {
                constexpr int WORTH[6] = {0, 7000, 7000, 11000, 18000, 0};
                if (cheap[type] & bit(m.from())) s += WORTH[type];
                if (cheap[type] & bit(to)) s -= WORTH[type];
            }
            if (pos_.gives_check(checks, m) && pos_.see_ge(m, -75)) s += 12000;
            score_[i] = s;
        }
    }

   public:
    int last_score = 0;

    MovePicker(const Position& p, Histories& h, const PieceTo* const* cont, Move hash, Move killer, bool noisy_only, int see_margin)
        : pos_(p), hist_(h), cont_(cont), hash_(hash), killer_(killer), noisy_only_(noisy_only), see_margin_(see_margin) {
        if (hash_ && !((!noisy_only_ || hash_.is_noisy()) && pos_.is_legal(hash_))) hash_ = NO_MOVE;
        if (!hash_) stage_ = GEN_NOISY_STAGE;
        if (killer_ == hash_ || killer_.is_noisy()) killer_ = NO_MOVE;
    }

    // Passing skip_quiets drops the remaining quiet moves.
    Move next(bool skip_quiets) {
        switch (stage_) {
            case HASH:
                stage_ = GEN_NOISY_STAGE;
                return hash_;
            case GEN_NOISY_STAGE:
                list_.size = 0;
                generate<GEN_NOISY>(pos_, list_);
                cur_ = 0;
                end_ = list_.size;
                score_noisy();
                stage_ = GOOD_NOISY;
                [[fallthrough]];
            case GOOD_NOISY:
                while (cur_ < end_) {
                    const Move m = take_best();
                    if (m == hash_) continue;
                    last_score = score_[cur_ - 1];
                    if (!pos_.see_ge(m, see_margin_ - last_score / 40)) {
                        bad_moves_[bad_++] = m;
                        continue;
                    }
                    return m;
                }
                if (noisy_only_) {
                    stage_ = BAD_NOISY;
                    cur_ = 0;
                    return next(skip_quiets);
                }
                stage_ = KILLER;
                [[fallthrough]];
            case KILLER:
                stage_ = GEN_QUIET_STAGE;
                if (!skip_quiets && killer_ && pos_.is_legal(killer_)) return killer_;
                [[fallthrough]];
            case GEN_QUIET_STAGE:
                if (!skip_quiets) {
                    list_.size = 0;
                    generate<GEN_QUIET>(pos_, list_);
                    cur_ = 0;
                    end_ = list_.size;
                    score_quiets();
                }
                stage_ = QUIETS;
                [[fallthrough]];
            case QUIETS:
                if (!skip_quiets)
                    while (cur_ < end_) {
                        const Move m = take_best();
                        if (m == hash_ || m == killer_) continue;
                        last_score = score_[cur_ - 1];
                        return m;
                    }
                stage_ = BAD_NOISY;
                cur_ = 0;
                [[fallthrough]];
            case BAD_NOISY:
                if (cur_ < bad_) return bad_moves_[cur_++];
                stage_ = DONE;
                [[fallthrough]];
            default: return NO_MOVE;
        }
    }

    bool in_bad_noisy() const { return stage_ == BAD_NOISY; }
};

}  // namespace LARK_NS
