#include "bitboard.h"

#include <cstring>

Magic BishopMagics[64];
Magic RookMagics[64];
Bitboard PawnAttackTable[2][64];
Bitboard KnightAttackTable[64];
Bitboard KingAttackTable[64];
Bitboard BetweenTable[64][64];
Bitboard LineTable[64][64];

namespace {

Bitboard rookTable[0x19000];
Bitboard bishopTable[0x1480];

// xorshift64* generator with a fixed seed: deterministic magic numbers.
struct Prng {
    u64 s;
    u64 next() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return s * 2685821657736338717ULL;
    }
    u64 sparse() { return next() & next() & next(); }
};

void initMagics(Magic* magics, Bitboard* table, bool bishop) {
    static Bitboard occs[4096], refs[4096];
    static int epoch[4096];
    std::memset(epoch, 0, sizeof(epoch));
    int attempt = 0;
    Prng rng{bishop ? 0x8C1D7F3B5A29E641ULL : 0x35F9C2A1D47B6E8DULL};

    for (int s = 0; s < 64; ++s) {
        Bitboard edges = ((rankBB(0) | rankBB(7)) & ~rankBB(rankOf(s))) |
                         ((fileBB(0) | fileBB(7)) & ~fileBB(fileOf(s)));
        Magic& m = magics[s];
        m.mask = slidingAttacksSlow(s, 0, bishop) & ~edges;
        m.shift = 64 - popcount(m.mask);
        m.table = table;

        int size = 0;
        Bitboard occ = 0;
        do {  // enumerate all subsets of the mask
            occs[size] = occ;
            refs[size] = slidingAttacksSlow(s, occ, bishop);
            ++size;
            occ = (occ - m.mask) & m.mask;
        } while (occ);

        for (;;) {
            m.magic = rng.sparse();
            if (popcount((m.mask * m.magic) >> 56) < 6)
                continue;
            ++attempt;
            bool ok = true;
            for (int i = 0; i < size && ok; ++i) {
                u64 idx = (occs[i] * m.magic) >> m.shift;
                if (epoch[idx] != attempt) {
                    epoch[idx] = attempt;
                    m.table[idx] = refs[i];
                } else if (m.table[idx] != refs[i]) {
                    ok = false;
                }
            }
            if (ok)
                break;
        }
        table += size;
    }
}

}  // namespace

Bitboard slidingAttacksSlow(int sq, Bitboard occ, bool bishop) {
    static const int rookDirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    static const int bishopDirs[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    const int(*dirs)[2] = bishop ? bishopDirs : rookDirs;
    Bitboard result = 0;
    for (int d = 0; d < 4; ++d) {
        int f = fileOf(sq) + dirs[d][0];
        int r = rankOf(sq) + dirs[d][1];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            int t = makeSquare(f, r);
            result |= bit(t);
            if (occ & bit(t))
                break;
            f += dirs[d][0];
            r += dirs[d][1];
        }
    }
    return result;
}

void initBitboards() {
    static bool done = false;
    if (done)
        return;
    done = true;

    for (int s = 0; s < 64; ++s) {
        int f = fileOf(s), r = rankOf(s);
        auto step = [&](int df, int dr) -> Bitboard {
            int nf = f + df, nr = r + dr;
            return (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) ? bit(makeSquare(nf, nr)) : 0;
        };
        PawnAttackTable[WHITE][s] = step(-1, 1) | step(1, 1);
        PawnAttackTable[BLACK][s] = step(-1, -1) | step(1, -1);
        KnightAttackTable[s] = step(1, 2) | step(2, 1) | step(2, -1) | step(1, -2) |
                               step(-1, -2) | step(-2, -1) | step(-2, 1) | step(-1, 2);
        KingAttackTable[s] = step(1, 0) | step(1, 1) | step(0, 1) | step(-1, 1) |
                             step(-1, 0) | step(-1, -1) | step(0, -1) | step(1, -1);
    }

    initMagics(RookMagics, rookTable, false);
    initMagics(BishopMagics, bishopTable, true);

    for (int a = 0; a < 64; ++a) {
        for (int b = 0; b < 64; ++b) {
            BetweenTable[a][b] = 0;
            LineTable[a][b] = 0;
            for (int bishop = 0; bishop < 2; ++bishop) {
                if (a != b && (slidingAttacksSlow(a, 0, bishop) & bit(b))) {
                    LineTable[a][b] = (slidingAttacksSlow(a, 0, bishop) & slidingAttacksSlow(b, 0, bishop)) |
                                      bit(a) | bit(b);
                    BetweenTable[a][b] = slidingAttacksSlow(a, bit(b), bishop) &
                                         slidingAttacksSlow(b, bit(a), bishop);
                }
            }
        }
    }
}
