// Tidewater - attack table initialisation. Magic numbers are searched at startup
// with a fixed-seed PRNG (deterministic), validated against a ray walker.
#include "bitboard.h"
#include <cstdlib>
#include <cstdio>
#include <vector>

Magic RookMagics[64];
Magic BishopMagics[64];
Bitboard PawnAttacks[2][64];
Bitboard KnightAttacks[64];
Bitboard KingAttacks[64];
Bitboard BetweenBB[64][64];
Bitboard LineBB[64][64];
int SqDist[64][64];

static Bitboard RookTable[0x19000];   // 102400 entries
static Bitboard BishopTable[0x1480];  // 5248 entries

namespace {

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t next() {  // xorshift64*
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return s * 2685821657736338717ULL;
    }
    uint64_t sparse() { return next() & next() & next(); }
};

Bitboard ray_walk(int s, Bitboard occ, const int dirs[4][2]) {
    Bitboard att = 0;
    int f0 = file_of(s), r0 = rank_of(s);
    for (int d = 0; d < 4; d++) {
        int f = f0 + dirs[d][0], r = r0 + dirs[d][1];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            int t = make_sq(f, r);
            att |= sq_bb(t);
            if (occ & sq_bb(t)) break;
            f += dirs[d][0]; r += dirs[d][1];
        }
    }
    return att;
}

const int RookDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
const int BishopDirs[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

void init_magics(Magic* magics, Bitboard* table, const int dirs[4][2], uint64_t seed) {
    Rng rng(seed);
    Bitboard* ptr = table;
    std::vector<Bitboard> occs(4096), refs(4096);
    std::vector<int> epoch(4096, 0);
    int cur = 0;
    for (int s = 0; s < 64; s++) {
        Bitboard edges = ((RANK_1_BB | RANK_8_BB) & ~rank_bb(rank_of(s))) |
                         ((FILE_A_BB | FILE_H_BB) & ~file_bb(file_of(s)));
        Magic& m = magics[s];
        m.mask = ray_walk(s, 0, dirs) & ~edges;
        int bits = popcount(m.mask);
        m.shift = 64 - bits;
        m.attacks = ptr;
        int size = 0;
        Bitboard b = 0;
        do {  // Carry-Rippler enumeration of all subsets of the mask
            occs[size] = b;
            refs[size] = ray_walk(s, b, dirs);
            size++;
            b = (b - m.mask) & m.mask;
        } while (b);
        for (;;) {
            m.magic = rng.sparse();
            if (popcount((m.mask * m.magic) >> 56) < 6) continue;
            cur++;
            bool ok = true;
            for (int i = 0; i < size && ok; i++) {
                unsigned idx = m.index(occs[i]);
                if (epoch[idx] < cur) {
                    epoch[idx] = cur;
                    m.attacks[idx] = refs[i];
                } else if (m.attacks[idx] != refs[i]) {
                    ok = false;
                }
            }
            if (ok) break;
        }
        ptr += size;
    }
}

}  // namespace

Bitboard slow_rook_attacks(int s, Bitboard occ) { return ray_walk(s, occ, RookDirs); }
Bitboard slow_bishop_attacks(int s, Bitboard occ) { return ray_walk(s, occ, BishopDirs); }

void init_bitboards() {
    for (int s = 0; s < 64; s++) {
        int f = file_of(s), r = rank_of(s);
        Bitboard b = sq_bb(s);
        PawnAttacks[WHITE][s] = pawn_attacks_bb(WHITE, b);
        PawnAttacks[BLACK][s] = pawn_attacks_bb(BLACK, b);
        Bitboard n = 0, k = 0;
        const int kn[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
        for (auto& d : kn) {
            int ff = f + d[0], rr = r + d[1];
            if (ff >= 0 && ff < 8 && rr >= 0 && rr < 8) n |= sq_bb(make_sq(ff, rr));
        }
        for (int df = -1; df <= 1; df++)
            for (int dr = -1; dr <= 1; dr++) {
                if (!df && !dr) continue;
                int ff = f + df, rr = r + dr;
                if (ff >= 0 && ff < 8 && rr >= 0 && rr < 8) k |= sq_bb(make_sq(ff, rr));
            }
        KnightAttacks[s] = n;
        KingAttacks[s] = k;
        for (int t = 0; t < 64; t++) {
            int df = std::abs(file_of(t) - f), dr = std::abs(rank_of(t) - r);
            SqDist[s][t] = df > dr ? df : dr;
        }
    }
    init_magics(RookMagics, RookTable, RookDirs, 0x9E3779B97F4A7C15ULL);
    init_magics(BishopMagics, BishopTable, BishopDirs, 0xD1B54A32D192ED03ULL);

    for (int a = 0; a < 64; a++)
        for (int b = 0; b < 64; b++) {
            BetweenBB[a][b] = 0;
            LineBB[a][b] = 0;
            if (a == b) continue;
            if (slow_rook_attacks(a, 0) & sq_bb(b)) {
                BetweenBB[a][b] = slow_rook_attacks(a, sq_bb(b)) & slow_rook_attacks(b, sq_bb(a));
                LineBB[a][b] = (slow_rook_attacks(a, 0) & slow_rook_attacks(b, 0)) | sq_bb(a) | sq_bb(b);
            } else if (slow_bishop_attacks(a, 0) & sq_bb(b)) {
                BetweenBB[a][b] = slow_bishop_attacks(a, sq_bb(b)) & slow_bishop_attacks(b, sq_bb(a));
                LineBB[a][b] = (slow_bishop_attacks(a, 0) & slow_bishop_attacks(b, 0)) | sq_bb(a) | sq_bb(b);
            }
        }
}

std::string sq_to_str(int s) {
    std::string r;
    r += char('a' + file_of(s));
    r += char('1' + rank_of(s));
    return r;
}

std::string move_to_uci(Move m) {
    if (m == MOVE_NONE) return "0000";
    if (m == MOVE_NULL) return "0000";
    std::string r = sq_to_str(from_sq(m)) + sq_to_str(to_sq(m));
    if (is_promo(m)) r += "nbrq"[promo_type(m) - KNIGHT];
    return r;
}
