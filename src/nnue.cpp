// Tidewater - NNUE inference
#include "nnue.h"
#include "eval.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#if defined(__AVX2__) || defined(__SSE2__)
#include <immintrin.h>
#endif

extern const unsigned char EmbeddedNet[];
extern const size_t EmbeddedNetSize;

namespace NNUE {

namespace {
alignas(64) int16_t W1[KB * 768 * H];
alignas(64) int16_t B1[H];
alignas(64) int16_t W2[NB][2 * H];
int32_t B2[NB];
int OutScale = 400;
bool loaded = false;
std::string desc = "none";

// King bucket of a perspective's own king (relative square, already mirrored to files a-d)
constexpr int bucket_of_rel_king(int rk) {
    if (KB == 1) return 0;
    int r = rk >> 3, f = rk & 7;
    if (r == 0) return f <= 1 ? 0 : 1;
    return r == 1 ? 2 : 3;
}

struct KInfo {
    int base;  // first feature index of the bucket
    int flip;  // xor applied to relative squares (56 for black) ^ (7 when mirrored)
};

inline KInfo kinfo(Color persp, int ksq) {
    int flip = persp == WHITE ? 0 : 56;
    if (KB > 1 && ((ksq ^ flip) & 7) >= 4) flip ^= 7;
    return {bucket_of_rel_king(ksq ^ flip) * 768, flip};
}

inline int feature(Color persp, Piece pc, int sq, KInfo k) {
    int rel = color_of(pc) != persp;
    return k.base + (rel * 6 + type_of(pc)) * 64 + (sq ^ k.flip);
}

inline void add_row(int16_t* acc, const int16_t* w) {
    for (int i = 0; i < H; i++) acc[i] += w[i];
}
}  // namespace

bool available() { return loaded; }
std::string description() { return desc; }

bool load_memory(const unsigned char* data, size_t size) {
    const size_t header = KB == 1 ? 16 : 20;
    size_t need = header + sizeof(W1) + sizeof(B1) + sizeof(W2) + sizeof(B2);
    if (size != need || std::memcmp(data, KB == 1 ? "TWN3" : "TWN4", 4) != 0) return false;
    uint32_t h, nb, sc, kb = 1;
    std::memcpy(&h, data + 4, 4);
    std::memcpy(&nb, data + 8, 4);
    std::memcpy(&sc, data + 12, 4);
    if (KB > 1) std::memcpy(&kb, data + 16, 4);
    if (h != uint32_t(H) || nb != uint32_t(NB) || kb != uint32_t(KB) || sc < 50 || sc > 2000) return false;
    OutScale = int(sc);
    const unsigned char* p = data + header;
    std::memcpy(W1, p, sizeof(W1)); p += sizeof(W1);
    std::memcpy(B1, p, sizeof(B1)); p += sizeof(B1);
    std::memcpy(W2, p, sizeof(W2)); p += sizeof(W2);
    std::memcpy(B2, p, sizeof(B2));
    loaded = true;
    return true;
}

bool load_file(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<unsigned char> buf;
    unsigned char tmp[65536];
    size_t n;
    while ((n = std::fread(tmp, 1, sizeof(tmp), f)) > 0) buf.insert(buf.end(), tmp, tmp + n);
    std::fclose(f);
    bool ok = load_memory(buf.data(), buf.size());
    if (ok) desc = path;
    return ok;
}

bool load_embedded() {
    if (EmbeddedNetSize == 0) return false;
    bool ok = load_memory(EmbeddedNet, EmbeddedNetSize);
    if (ok) desc = "embedded";
    return ok;
}

void refresh_persp(Accumulator& acc, const Position& pos, Color c) {
    KInfo k = kinfo(c, pos.king_sq(c));
    std::memcpy(acc.v[c], B1, sizeof(B1));
    Bitboard b = pos.pieces();
    while (b) {
        int s = pop_lsb(b);
        add_row(acc.v[c], &W1[feature(c, pos.piece_on(s), s, k) * H]);
    }
    acc.computed[c] = true;
}

void refresh(Accumulator& acc, const Position& pos) {
    refresh_persp(acc, pos, WHITE);
    refresh_persp(acc, pos, BLACK);
}

void dirty_for_move(const Position& pos, Move m, DirtyPiece& dp) {
    dp.n = 0;
    Color us = pos.stm;
    int from = from_sq(m), to = to_sq(m), flag = move_flag(m);
    Piece pc = pos.piece_on(from);
    dp.refresh[WHITE] = dp.refresh[BLACK] = false;
    if (KB > 1 && type_of(pc) == KING) {
        KInfo a = kinfo(us, from), b = kinfo(us, to);
        dp.refresh[us] = a.base != b.base || a.flip != b.flip;
    }
    if (flag == F_KCASTLE || flag == F_QCASTLE) {
        int rfrom = flag == F_KCASTLE ? relative_sq(us, H1) : relative_sq(us, A1);
        int rto = flag == F_KCASTLE ? relative_sq(us, F1) : relative_sq(us, D1);
        dp.pc[0] = pc; dp.from[0] = from; dp.to[0] = to;
        dp.pc[1] = make_piece(us, ROOK); dp.from[1] = rfrom; dp.to[1] = rto;
        dp.n = 2;
        return;
    }
    if (flag == F_EP) {
        int capsq = to - pawn_push(us);
        dp.pc[dp.n] = pos.piece_on(capsq); dp.from[dp.n] = capsq; dp.to[dp.n] = NO_SQ; dp.n++;
    } else if (is_capture(m)) {
        dp.pc[dp.n] = pos.piece_on(to); dp.from[dp.n] = to; dp.to[dp.n] = NO_SQ; dp.n++;
    }
    if (is_promo(m)) {
        dp.pc[dp.n] = pc; dp.from[dp.n] = from; dp.to[dp.n] = NO_SQ; dp.n++;
        dp.pc[dp.n] = make_piece(us, promo_type(m)); dp.from[dp.n] = NO_SQ; dp.to[dp.n] = to; dp.n++;
    } else {
        dp.pc[dp.n] = pc; dp.from[dp.n] = from; dp.to[dp.n] = to; dp.n++;
    }
}

// ---- hot kernels: one generic body, compiled for the baseline target and (on x86) for AVX2,
// selected at run time from CPUID (checked path; the default build stays x86-64-v2).
namespace {
[[maybe_unused]] bool HasAVX2 = false;

inline __attribute__((always_inline)) void update_body(const Accumulator& prev, Accumulator& next, const DirtyPiece& dp,
                                                       int c, KInfo kin) {
    {
        const int16_t* add[4];
        const int16_t* sub[4];
        int na = 0, ns = 0;
        for (int k = 0; k < dp.n; k++) {
            if (dp.from[k] != NO_SQ) sub[ns++] = &W1[feature(Color(c), dp.pc[k], dp.from[k], kin) * H];
            if (dp.to[k] != NO_SQ) add[na++] = &W1[feature(Color(c), dp.pc[k], dp.to[k], kin) * H];
        }
        const int16_t* src = prev.v[c];
        int16_t* dst = next.v[c];
        if (na == 1 && ns == 1) {
            const int16_t *a0 = add[0], *s0 = sub[0];
            for (int i = 0; i < H; i++) dst[i] = int16_t(src[i] + a0[i] - s0[i]);
        } else if (na == 1 && ns == 2) {
            const int16_t *a0 = add[0], *s0 = sub[0], *s1 = sub[1];
            for (int i = 0; i < H; i++) dst[i] = int16_t(src[i] + a0[i] - s0[i] - s1[i]);
        } else if (na == 2 && ns == 2) {
            const int16_t *a0 = add[0], *a1 = add[1], *s0 = sub[0], *s1 = sub[1];
            for (int i = 0; i < H; i++) dst[i] = int16_t(src[i] + a0[i] + a1[i] - s0[i] - s1[i]);
        } else {
            for (int i = 0; i < H; i++) dst[i] = src[i];
            for (int k = 0; k < ns; k++)
                for (int i = 0; i < H; i++) dst[i] = int16_t(dst[i] - sub[k][i]);
            for (int k = 0; k < na; k++)
                for (int i = 0; i < H; i++) dst[i] = int16_t(dst[i] + add[k][i]);
        }
    }
    next.computed[c] = true;
}

void update_default(const Accumulator& prev, Accumulator& next, const DirtyPiece& dp, int c, KInfo kin) {
    update_body(prev, next, dp, c, kin);
}

int output_default(const int16_t* us, const int16_t* them, const int16_t* W2b) {
    int64_t sum = 0;
#if defined(__AVX2__)
    const __m256i zero = _mm256_setzero_si256();
    const __m256i qa = _mm256_set1_epi16(QA);
    __m256i s0 = _mm256_setzero_si256(), s1 = _mm256_setzero_si256();
    for (int i = 0; i < H; i += 16) {
        __m256i a = _mm256_min_epi16(_mm256_max_epi16(_mm256_load_si256((const __m256i*)(us + i)), zero), qa);
        __m256i w = _mm256_load_si256((const __m256i*)(W2b + i));
        s0 = _mm256_add_epi32(s0, _mm256_madd_epi16(a, _mm256_mullo_epi16(a, w)));
        __m256i b = _mm256_min_epi16(_mm256_max_epi16(_mm256_load_si256((const __m256i*)(them + i)), zero), qa);
        __m256i w2 = _mm256_load_si256((const __m256i*)(W2b + H + i));
        s1 = _mm256_add_epi32(s1, _mm256_madd_epi16(b, _mm256_mullo_epi16(b, w2)));
    }
    alignas(32) int32_t t0[8], t1[8];
    _mm256_store_si256((__m256i*)t0, s0);
    _mm256_store_si256((__m256i*)t1, s1);
    for (int i = 0; i < 8; i++) sum += int64_t(t0[i]) + int64_t(t1[i]);
#elif defined(__SSE2__)
    const __m128i zero = _mm_setzero_si128();
    const __m128i qa = _mm_set1_epi16(QA);
    __m128i s0 = _mm_setzero_si128(), s1 = _mm_setzero_si128();
    for (int i = 0; i < H; i += 8) {
        __m128i a = _mm_min_epi16(_mm_max_epi16(_mm_load_si128((const __m128i*)(us + i)), zero), qa);
        __m128i w = _mm_load_si128((const __m128i*)(W2b + i));
        s0 = _mm_add_epi32(s0, _mm_madd_epi16(a, _mm_mullo_epi16(a, w)));
        __m128i b = _mm_min_epi16(_mm_max_epi16(_mm_load_si128((const __m128i*)(them + i)), zero), qa);
        __m128i w2 = _mm_load_si128((const __m128i*)(W2b + H + i));
        s1 = _mm_add_epi32(s1, _mm_madd_epi16(b, _mm_mullo_epi16(b, w2)));
    }
    alignas(16) int32_t t0[4], t1[4];
    _mm_store_si128((__m128i*)t0, s0);
    _mm_store_si128((__m128i*)t1, s1);
    for (int i = 0; i < 4; i++) sum += int64_t(t0[i]) + int64_t(t1[i]);
#else
    for (int i = 0; i < H; i++) {
        int a = us[i] < 0 ? 0 : (us[i] > QA ? QA : us[i]);
        int b = them[i] < 0 ? 0 : (them[i] > QA ? QA : them[i]);
        sum += int64_t(a) * int16_t(a * W2b[i]) + int64_t(b) * int16_t(b * W2b[H + i]);
    }
#endif
    return int(sum / QA);
}

#if (defined(__x86_64__) || defined(_M_X64)) && !defined(__AVX2__) && defined(__GNUC__)
#define TW_DISPATCH_AVX2 1
__attribute__((target("avx2"))) void update_avx2(const Accumulator& prev, Accumulator& next, const DirtyPiece& dp, int c,
                                                KInfo kin) {
    update_body(prev, next, dp, c, kin);
}

__attribute__((target("avx2"))) int output_avx2(const int16_t* us, const int16_t* them, const int16_t* W2b) {
    const __m256i zero = _mm256_setzero_si256();
    const __m256i qa = _mm256_set1_epi16(QA);
    __m256i s0 = _mm256_setzero_si256(), s1 = _mm256_setzero_si256();
    for (int i = 0; i < H; i += 16) {
        __m256i a = _mm256_min_epi16(_mm256_max_epi16(_mm256_load_si256((const __m256i*)(us + i)), zero), qa);
        __m256i w = _mm256_load_si256((const __m256i*)(W2b + i));
        s0 = _mm256_add_epi32(s0, _mm256_madd_epi16(a, _mm256_mullo_epi16(a, w)));
        __m256i b = _mm256_min_epi16(_mm256_max_epi16(_mm256_load_si256((const __m256i*)(them + i)), zero), qa);
        __m256i w2 = _mm256_load_si256((const __m256i*)(W2b + H + i));
        s1 = _mm256_add_epi32(s1, _mm256_madd_epi16(b, _mm256_mullo_epi16(b, w2)));
    }
    alignas(32) int32_t t0[8], t1[8];
    _mm256_store_si256((__m256i*)t0, s0);
    _mm256_store_si256((__m256i*)t1, s1);
    int64_t sum = 0;
    for (int i = 0; i < 8; i++) sum += int64_t(t0[i]) + int64_t(t1[i]);
    return int(sum / QA);
}
#endif

struct DispatchInit {
    DispatchInit() {
#ifdef TW_DISPATCH_AVX2
        __builtin_cpu_init();
        HasAVX2 = __builtin_cpu_supports("avx2");
        if (std::getenv("TIDEWATER_NO_AVX2")) HasAVX2 = false;  // test hook: force the baseline kernels
#endif
    }
} dispatchInit;
}  // namespace

bool uses_avx2() {
#if defined(__AVX2__)
    return true;
#else
    return HasAVX2;
#endif
}

void update_persp(const Accumulator& prev, Accumulator& next, const DirtyPiece& dp, Color c, const Position& pos) {
    KInfo kin = kinfo(c, pos.king_sq(c));
#ifdef TW_DISPATCH_AVX2
    if (HasAVX2) { update_avx2(prev, next, dp, c, kin); return; }
#endif
    update_default(prev, next, dp, c, kin);
}

void update(const Accumulator& prev, Accumulator& next, const DirtyPiece& dp, const Position& pos) {
    for (Color c : {WHITE, BLACK}) {
        if (dp.refresh[c]) refresh_persp(next, pos, c);
        else update_persp(prev, next, dp, c, pos);
    }
}

int output(const Accumulator& acc, Color stm, int pieceCount) {
    const int bk = (pieceCount - 2) / 4;
    int s;
#ifdef TW_DISPATCH_AVX2
    if (HasAVX2) s = output_avx2(acc.v[stm], acc.v[~stm], W2[bk]);
    else
#endif
        s = output_default(acc.v[stm], acc.v[~stm], W2[bk]);
    int64_t out = int64_t(s) + B2[bk];
    return int(out * OutScale / (QA * QB));
}

int evaluate(const Position& pos) {
    Accumulator acc;
    refresh(acc, pos);
    return output(acc, pos.stm, popcount(pos.pieces()));
}

}  // namespace NNUE
