// Staged move ordering: hash move, good captures, killer, quiets, bad captures.
#pragma once

#include "attacks.h"
#include "history.h"
#include "movegen.h"
#include "params.h"
#include "simd.h"

namespace LARK_NS {

class MovePicker {
    enum Stage : int { HASH, GEN_NOISY_STAGE, GOOD_NOISY, KILLER, GEN_QUIET_STAGE, QUIETS, BAD_NOISY, DONE };

    int ply_;
    const Position& pos_;
    Histories& hist_;
    const PieceTo* const* cont_;
    Move hash_, killer_;
    const Position::CheckInfo* checks_;
    const AttackMaps* maps_;
    Position::CheckInfo own_checks_;
    int stage_ = HASH;
    bool noisy_only_;
    int see_margin_;
    int cur_ = 0, end_ = 0, bad_ = 0;
    MoveList list_;
    // Score times 256 plus 255 minus the place in the list, so that the largest
    // key also tells where the first best move stands.
    i32 key_[MAX_MOVES + 8];
    Move bad_moves_[MAX_MOVES];

    static i32 key_of(int score, int at) { return score * 256 + 255 - at; }

    Move take_best() {
#if defined(__AVX2__)
        const auto load = [&](int i) { return _mm256_loadu_si256(reinterpret_cast<const __m256i*>(key_ + i)); };
        __m256i top = load(cur_);
        for (int i = cur_ + 8; i < end_; i += 8) top = _mm256_max_epi32(top, load(i));
        __m128i t = _mm_max_epi32(_mm256_castsi256_si128(top), _mm256_extracti128_si256(top, 1));
        t = _mm_max_epi32(t, _mm_shuffle_epi32(t, 0x4E));
        t = _mm_max_epi32(t, _mm_shuffle_epi32(t, 0xB1));
        const i32 key = _mm_cvtsi128_si32(t);
#else
        i32 key = key_[cur_];
        for (int i = cur_ + 1; i < end_; ++i) key = std::max(key, key_[i]);
#endif
        const int best = 255 - (key & 255);
        last_score = key >> 8;
        key_[best] = key_of(key_[cur_] >> 8, best);
        const Move m = list_.moves[best];
        list_.moves[best] = list_.moves[cur_++];
        return m;
    }

    void end_keys() {
#if defined(__AVX2__)
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(key_ + end_), _mm256_set1_epi32(INT32_MIN));
#endif
    }

    void score_noisy() {
        for (int i = cur_; i < end_; ++i) {
            const Move m = list_.moves[i];
            int s = 0;
            if (m.is_capture()) s += param::pick_victim * SEE_VALUE[pos_.captured_type(m)] / 8 + hist_.capture_entry(pos_, m) * param::pick_cap_hist / 64;
            if (m.is_promo()) s += m.promo() == QUEEN ? 14000 : -20000;
            key_[i] = key_of(s, i);
        }
        end_keys();
    }

    void score_quiets() {
        const int us = pos_.stm, them = us ^ 1;
        // Squares where a piece would be attacked by something cheaper.
        u64 cheap[6]{};
        if (maps_) {
            const u64* a = maps_->by[them];
            cheap[KNIGHT] = cheap[BISHOP] = a[PAWN];
            cheap[ROOK] = a[PAWN] | a[KNIGHT] | a[BISHOP];
            cheap[QUEEN] = cheap[ROOK] | a[ROOK];
        } else {
            const u64 occupied = pos_.occ();
            u64 a = pawn_attacks_bb(them, pos_.pieces(them, PAWN));
            cheap[KNIGHT] = cheap[BISHOP] = a;
            for (u64 b = pos_.pieces(them, KNIGHT); b;) a |= ATT.knight[pop_lsb(b)];
            for (u64 b = pos_.pieces(them, BISHOP); b;) a |= bishop_attacks(pop_lsb(b), occupied);
            cheap[ROOK] = a;
            for (u64 b = pos_.pieces(them, ROOK); b;) a |= rook_attacks(pop_lsb(b), occupied);
            cheap[QUEEN] = a;
        }

        // Enemy pieces worth more than a pawn, a minor piece or a rook.
        const u64 heavy = pos_.pieces(them, ROOK) | pos_.pieces(them, QUEEN), pieces = heavy | pos_.pieces(them, KNIGHT) | pos_.pieces(them, BISHOP);
        const u64 bigger[4] = {pieces, heavy, heavy, pos_.pieces(them, QUEEN)};

        const Position::CheckInfo& checks = checks_ ? *checks_ : (own_checks_ = pos_.check_info());
        const PieceTo& pawn = hist_.pawn_table(pos_);

        for (int i = cur_; i < end_; ++i) {
            const Move m = list_.moves[i];
            const int pc = pos_.board[m.from()], to = m.to(), type = type_of(pc);
            int s = param::pick_main * hist_.quiet_entry(pos_, m) + param::pick_pawn * pawn[pc][to] +
                    param::pick_cont0 * (*cont_[0])[pc][to] + param::pick_cont1 * (*cont_[1])[pc][to] +
                    param::pick_cont2 * (*cont_[2])[pc][to] + param::pick_cont3 * (*cont_[3])[pc][to] +
                    param::pick_cont5 * (*cont_[5])[pc][to];
            if (ply_ < 4) s += param::pick_low * hist_.low_ply[ply_][m.from_to()] / (1 + ply_);
            s /= 16;
            if (type != PAWN && type != KING) {
                const int worth = type == QUEEN ? param::worth_queen : type == ROOK ? param::worth_rook : param::worth_minor;
                if (cheap[type] & bit(m.from())) s += worth;
                if (cheap[type] & bit(to)) s -= worth;
            }
            if (pos_.gives_check(checks, m) && pos_.see_ge(m, -param::pick_see_check)) s += param::pick_check;
            // Moves that attack something more valuable.
            if (param::pick_attack && type < QUEEN) {
                const u64 seen = type == PAWN ? pawn_attacks_bb(us, bit(to)) : type == KNIGHT ? ATT.knight[to] : type == BISHOP ? bishop_attacks(to, pos_.occ()) : rook_attacks(to, pos_.occ());
                if (seen & bigger[type]) s += param::pick_attack;
            }
            key_[i] = key_of(s, i);
        }
        end_keys();
    }

   public:
    int last_score = 0;

    MovePicker(const Position& p, Histories& h, const PieceTo* const* cont, Move hash, Move killer, bool noisy_only, int see_margin, int ply = 99,
               const Position::CheckInfo* checks = nullptr, const AttackMaps* maps = nullptr)
        : ply_(ply), pos_(p), hist_(h), cont_(cont), hash_(hash), killer_(killer), checks_(checks), maps_(maps), noisy_only_(noisy_only), see_margin_(see_margin) {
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
                    if (!pos_.see_ge(m, see_margin_ - last_score * param::pick_good / 1040)) {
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
