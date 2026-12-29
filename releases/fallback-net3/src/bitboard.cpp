#include "bitboard.h"

#include <cassert>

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

// Magic multipliers found by a seeded random search (xorshift64*, sparse
// candidates) written for this engine; init checks every one of them.
constexpr u64 RookMagicNumbers[64] = {
    0x0200104200810020ULL, 0x02c0044020001000ULL, 0x4080200010000880ULL, 0x0480100080040801ULL,
    0x12001020080200fcULL, 0x4100080201008400ULL, 0x1080008001000200ULL, 0x0200040180462201ULL,
    0x1a05800480400420ULL, 0x1001400020005001ULL, 0x1421002008110040ULL, 0x01020020100a0040ULL,
    0x0001800800810402ULL, 0x4c46800201440080ULL, 0x0824000204811008ULL, 0x0402000506008054ULL,
    0x0080218000400284ULL, 0x0140404010002002ULL, 0x0041010010402000ULL, 0x0280090020100101ULL,
    0x08b0808004000801ULL, 0x8006008004000280ULL, 0x8488040081021008ULL, 0x0800020001304084ULL,
    0x0000800080204000ULL, 0x0020004040100020ULL, 0x00100c8080102000ULL, 0x0c02000a00402010ULL,
    0x0008020040400400ULL, 0x0410020080800400ULL, 0x1000040101000200ULL, 0x0023104200008411ULL,
    0x80c0008061800040ULL, 0x2140004080802000ULL, 0x0210040800200020ULL, 0x8008081202004020ULL,
    0x2021802802800400ULL, 0x0084800200800401ULL, 0x0402100804000102ULL, 0x00c06410860010c7ULL,
    0x0280804010208002ULL, 0x8f60004000888020ULL, 0x0802200105110040ULL, 0x21a0120008420020ULL,
    0xd82c008040080800ULL, 0x8598020004008080ULL, 0x1710020004010100ULL, 0x9001000c93410002ULL,
    0x0084608008d30100ULL, 0x0840081004200220ULL, 0x1228822008100480ULL, 0x10062040100a0200ULL,
    0x0100100801000500ULL, 0x0054000200410040ULL, 0x08804a0810290400ULL, 0x0001800041000080ULL,
    0x0000800021004011ULL, 0x0204204102001082ULL, 0x1a0a008010200842ULL, 0x80d1000408100021ULL,
    0x0001001008000205ULL, 0x0091000c000a0803ULL, 0x0002025001082084ULL, 0x1204043444008102ULL,
};
constexpr u64 BishopMagicNumbers[64] = {
    0x0904480224240010ULL, 0x422021011a108140ULL, 0x843008c204420024ULL, 0x9144041881010040ULL,
    0x8004042128000200ULL, 0x084110423000045cULL, 0x0025042222c02008ULL, 0x8042084402080201ULL,
    0x0000101042081040ULL, 0x0040100400808210ULL, 0x000090042181a434ULL, 0x0800880a03290000ULL,
    0x0002011040010128ULL, 0x00100101a030b010ULL, 0x0000008094304000ULL, 0x0040088411011000ULL,
    0x0220287220710310ULL, 0x2004811001880100ULL, 0x0081002802022600ULL, 0x20c8088082004000ULL,
    0x800a841402a00090ULL, 0x220d000a10048400ULL, 0x4100800044100801ULL, 0x0201260280843020ULL,
    0x021040c084041408ULL, 0x1004040102100420ULL, 0x1000900012002201ULL, 0xac04010010100408ULL,
    0x0020840100802000ULL, 0x0008204182004200ULL, 0x0021404001080801ULL, 0x0008848930241402ULL,
    0x18b0082010442420ULL, 0x1814010582200400ULL, 0x1122002410120800ULL, 0x0204020080680080ULL,
    0x0244018200040050ULL, 0x0400890100421002ULL, 0xa01042144080a400ULL, 0x0008084090a10082ULL,
    0x3101108820200401ULL, 0x1040441008924431ULL, 0x4ac2001058002c02ULL, 0x018004a018000100ULL,
    0x0141400812010040ULL, 0x0001204088800100ULL, 0x0808500100400200ULL, 0x0010024045024244ULL,
    0x2002080208064020ULL, 0x20005100a8200000ULL, 0x0000014208243110ULL, 0x4800490420a80000ULL,
    0x0408102020410080ULL, 0x0000082128008010ULL, 0x00062012221a0000ULL, 0x0108082104421000ULL,
    0x8200844110100200ULL, 0x0004220088941140ULL, 0x2904000421280801ULL, 0x7028804813040900ULL,
    0x0852004004050408ULL, 0x04400d4004284890ULL, 0x2000481808948404ULL, 0x8240022811110010ULL,
};

void initMagics(Magic* magics, const u64* numbers, Bitboard* table, bool bishop) {
    for (int s = 0; s < 64; ++s) {
        Bitboard edges = ((rankBB(0) | rankBB(7)) & ~rankBB(rankOf(s))) |
                         ((fileBB(0) | fileBB(7)) & ~fileBB(fileOf(s)));
        Magic& m = magics[s];
        m.mask = slidingAttacksSlow(s, 0, bishop) & ~edges;
        m.shift = 64 - popcount(m.mask);
        m.table = table;
        m.magic = numbers[s];
        Bitboard occ = 0;
        do {  // enumerate all subsets of the mask
            const u64 idx = (occ * m.magic) >> m.shift;
            const Bitboard attacks = slidingAttacksSlow(s, occ, bishop);
            assert(m.table[idx] == 0 || m.table[idx] == attacks);
            m.table[idx] = attacks;
            occ = (occ - m.mask) & m.mask;
        } while (occ);
        table += 1ULL << popcount(m.mask);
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

    initMagics(RookMagics, RookMagicNumbers, rookTable, false);
    initMagics(BishopMagics, BishopMagicNumbers, bishopTable, true);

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
