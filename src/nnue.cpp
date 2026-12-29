#include "nnue.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

#if defined(QUILLON_EMBED_NET)
extern "C" {
extern const unsigned char quillonNetData[];
extern const unsigned char quillonNetEnd[];
}
#endif

namespace nnue {
namespace {

std::unique_ptr<Network> network;

struct Header {
    char magic[4];  // "QNN1"
    u32 version;
    u32 hl;
    u32 kingBuckets;
    u32 outputBuckets;
    u32 qa, qb, scale;
    u8 layout[32];
};
static_assert(sizeof(Header) == 64);

inline int orientation(Color persp, int ksq) {
    const int k = persp == WHITE ? ksq : ksq ^ 56;
    return (persp == WHITE ? 0 : 56) ^ (fileOf(k) >= 4 ? 7 : 0);
}

inline int kingBucket(const Network& nn, Color persp, int ksq) {
    int k = persp == WHITE ? ksq : ksq ^ 56;
    if (fileOf(k) >= 4)
        k ^= 7;
    return nn.layout[rankOf(k) * 4 + fileOf(k)];
}

inline int featureIndex(Color persp, int orient, int bucket, int piece, int sq) {
    const int own = colorOf(Piece(piece)) == persp;
    return bucket * 768 + (own ? 0 : 384) + int(typeOf(Piece(piece))) * 64 + (sq ^ orient);
}

// out = in + sum(adds) - sum(subs)
inline void applyFeatures(const Network& nn, i16* out, const i16* in, const int* adds, int nAdd,
                          const int* subs, int nSub) {
    const auto& w = nn.ftWeights;
#if defined(__AVX2__)
    constexpr int REG = 16;
    constexpr int CHUNK = 8;  // registers per block
    for (int base = 0; base < HL; base += CHUNK * REG) {
        __m256i r[CHUNK];
        for (int i = 0; i < CHUNK; ++i)
            r[i] = _mm256_load_si256(reinterpret_cast<const __m256i*>(in + base + i * REG));
        for (int a = 0; a < nAdd; ++a) {
            const i16* col = w[adds[a]] + base;
            for (int i = 0; i < CHUNK; ++i)
                r[i] = _mm256_add_epi16(r[i], _mm256_load_si256(reinterpret_cast<const __m256i*>(col + i * REG)));
        }
        for (int s = 0; s < nSub; ++s) {
            const i16* col = w[subs[s]] + base;
            for (int i = 0; i < CHUNK; ++i)
                r[i] = _mm256_sub_epi16(r[i], _mm256_load_si256(reinterpret_cast<const __m256i*>(col + i * REG)));
        }
        for (int i = 0; i < CHUNK; ++i)
            _mm256_store_si256(reinterpret_cast<__m256i*>(out + base + i * REG), r[i]);
    }
#else
    alignas(64) i16 tmp[HL];
    std::memcpy(tmp, in, sizeof(tmp));
    for (int a = 0; a < nAdd; ++a)
        for (int i = 0; i < HL; ++i)
            tmp[i] = i16(tmp[i] + w[adds[a]][i]);
    for (int s = 0; s < nSub; ++s)
        for (int i = 0; i < HL; ++i)
            tmp[i] = i16(tmp[i] - w[subs[s]][i]);
    std::memcpy(out, tmp, sizeof(tmp));
#endif
}

int forward(const Network& nn, const i16* us, const i16* them, int bucket) {
    const i16* wUs = nn.outWeights[bucket];
    const i16* wThem = wUs + HL;
#if defined(__AVX2__)
    const __m256i zero = _mm256_setzero_si256();
    const __m256i qa = _mm256_set1_epi16(QA);
    __m256i sumUs = zero, sumThem = zero;
    for (int i = 0; i < HL; i += 16) {
        __m256i a = _mm256_load_si256(reinterpret_cast<const __m256i*>(us + i));
        __m256i b = _mm256_load_si256(reinterpret_cast<const __m256i*>(them + i));
        a = _mm256_min_epi16(_mm256_max_epi16(a, zero), qa);
        b = _mm256_min_epi16(_mm256_max_epi16(b, zero), qa);
        const __m256i wa = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wUs + i));
        const __m256i wb = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(wThem + i));
        sumUs = _mm256_add_epi32(sumUs, _mm256_madd_epi16(_mm256_mullo_epi16(a, wa), a));
        sumThem = _mm256_add_epi32(sumThem, _mm256_madd_epi16(_mm256_mullo_epi16(b, wb), b));
    }
    auto hsum = [](__m256i v) {
        __m128i x = _mm_add_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
        x = _mm_add_epi32(x, _mm_shuffle_epi32(x, 0x4E));
        x = _mm_add_epi32(x, _mm_shuffle_epi32(x, 0xB1));
        return i64(_mm_cvtsi128_si32(x));
    };
    const i64 sum = hsum(sumUs) + hsum(sumThem);
#else
    i64 sum = 0;
    for (int i = 0; i < HL; ++i) {
        const int a = std::clamp<int>(us[i], 0, QA);
        const int b = std::clamp<int>(them[i], 0, QA);
        sum += i64(a * wUs[i]) * a + i64(b * wThem[i]) * b;
    }
#endif
    const i64 v = sum / QA + nn.outBias[bucket];
    return int(v * SCALE / (QA * QB));
}

inline int outputBucket(const Position& pos) {
    return std::min((popcount(pos.pieces()) - 2) / 4, OUTPUT_BUCKETS - 1);
}

void computeFromScratch(const Network& nn, i16* out, Color persp, const Position& pos) {
    const int ksq = pos.kingSq(persp);
    const int orient = orientation(persp, ksq), bucket = kingBucket(nn, persp, ksq);
    int adds[32];
    int n = 0;
    Bitboard occ = pos.pieces();
    while (occ) {
        const int s = popLsb(occ);
        adds[n++] = featureIndex(persp, orient, bucket, pos.pieceOn(s), s);
    }
    alignas(64) i16 bias[HL];
    std::memcpy(bias, nn.ftBias, sizeof(bias));
    applyFeatures(nn, out, bias, adds, n, nullptr, 0);
}

}  // namespace

namespace {

std::unique_ptr<Network> parse(const unsigned char* data, size_t size) {
    if (size < sizeof(Header))
        return nullptr;
    Header h;
    std::memcpy(&h, data, sizeof(h));
    if (std::memcmp(h.magic, "QNN1", 4) != 0 || h.version != 1 || h.hl != HL || h.kingBuckets < 1 ||
        h.kingBuckets > MAX_KING_BUCKETS || h.outputBuckets != OUTPUT_BUCKETS || h.qa != QA ||
        h.qb != QB || h.scale != SCALE)
        return nullptr;
    const size_t ft = size_t(h.kingBuckets) * 768 * HL;
    const size_t need = sizeof(Header) + 2 * (ft + HL + OUTPUT_BUCKETS * 2 * HL + OUTPUT_BUCKETS);
    if (size < need)
        return nullptr;
    for (int i = 0; i < 32; ++i)
        if (h.layout[i] >= h.kingBuckets)
            return nullptr;
    auto n = std::make_unique<Network>();
    std::memset(static_cast<void*>(n.get()), 0, sizeof(Network));
    const unsigned char* p = data + sizeof(Header);
    auto take = [&p](void* dst, size_t count) {
        std::memcpy(dst, p, count * 2);
        p += count * 2;
    };
    take(n->ftWeights, ft);
    take(n->ftBias, HL);
    take(n->outWeights, OUTPUT_BUCKETS * 2 * HL);
    take(n->outBias, OUTPUT_BUCKETS);
    n->kingBuckets = int(h.kingBuckets);
    std::memcpy(n->layout, h.layout, 32);
    return n;
}

bool readBytes(const std::string& path, std::vector<unsigned char>& data) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f)
        return false;
    unsigned char buf[1 << 16];
    size_t got;
    while ((got = std::fread(buf, 1, sizeof(buf), f)) > 0)
        data.insert(data.end(), buf, buf + got);
    std::fclose(f);
    return true;
}

}  // namespace

bool loadFromMemory(const unsigned char* data, size_t size) {
    auto n = parse(data, size);
    if (!n)
        return false;
    network = std::move(n);
    return true;
}

bool loadFromFile(const std::string& path) {
    std::vector<unsigned char> data;
    return readBytes(path, data) && loadFromMemory(data.data(), data.size());
}

std::shared_ptr<const Network> readFile(const std::string& path) {
    std::vector<unsigned char> data;
    if (!readBytes(path, data))
        return nullptr;
    return std::shared_ptr<const Network>(parse(data.data(), data.size()));
}

bool loadEmbedded() {
#if defined(QUILLON_EMBED_NET)
    return loadFromMemory(quillonNetData, size_t(quillonNetEnd - quillonNetData));
#else
    return false;
#endif
}

bool loaded() { return network != nullptr; }
const Network& net() { return *network; }

Evaluator::Evaluator() : stack(MAX_PLY + 8), dirty(MAX_PLY + 8), cache(2 * 2 * MAX_KING_BUCKETS) {
    for (auto& c : cache)
        c.valid = false;
}

void Evaluator::reset(const Position& pos) {
    active = chosen ? chosen : network.get();
    top = 0;
    for (auto& c : cache)
        c.valid = false;
    for (int c = 0; c < 2; ++c) {
        refresh(stack[0], Color(c), pos);
        stack[0].computed[c] = true;
    }
}

void Evaluator::push(const DirtyPieces& dp) {
    ++top;
    dirty[top] = dp;
    stack[top].computed[0] = stack[top].computed[1] = false;
}

void Evaluator::refresh(Accumulator& acc, Color persp, const Position& pos) {
    const int ksq = pos.kingSq(persp);
    const int orient = orientation(persp, ksq), bucket = kingBucket(*active, persp, ksq);
    const int mirrored = (orient & 7) != 0;
    CacheEntry& e = cache[(persp * 2 + mirrored) * MAX_KING_BUCKETS + bucket];
    if (!e.valid) {
        std::memcpy(e.v, active->ftBias, sizeof(e.v));
        std::memset(e.byColor, 0, sizeof(e.byColor));
        std::memset(e.byType, 0, sizeof(e.byType));
        e.valid = true;
    }
    int adds[32], subs[32];
    int nAdd = 0, nSub = 0;
    for (int c = 0; c < 2; ++c) {
        for (int pt = PAWN; pt <= KING; ++pt) {
            const Bitboard now = pos.pieces(Color(c), PieceType(pt));
            const Bitboard before = e.byColor[c] & e.byType[pt];
            Bitboard a = now & ~before, r = before & ~now;
            const int pc = makePiece(Color(c), PieceType(pt));
            while (a)
                adds[nAdd++] = featureIndex(persp, orient, bucket, pc, popLsb(a));
            while (r)
                subs[nSub++] = featureIndex(persp, orient, bucket, pc, popLsb(r));
        }
    }
    applyFeatures(*active, e.v, e.v, adds, nAdd, subs, nSub);
    e.byColor[0] = pos.pieces(WHITE);
    e.byColor[1] = pos.pieces(BLACK);
    for (int pt = PAWN; pt <= KING; ++pt)
        e.byType[pt] = pos.pieces(PieceType(pt));
    std::memcpy(acc.v[persp], e.v, sizeof(e.v));
    acc.computed[persp] = true;
}

void Evaluator::update(Color persp, const Position& pos) {
    if (stack[top].computed[persp])
        return;
    const int ksq = pos.kingSq(persp);
    const int orient = orientation(persp, ksq), bucket = kingBucket(*active, persp, ksq);
    const int ourKing = makePiece(persp, KING);

    // Find the closest computed ancestor without a king bucket change between.
    int i = top;
    for (;;) {
        const DirtyPieces& dp = dirty[i];
        for (int k = 0; k < dp.n; ++k) {
            const DirtyPiece& d = dp.d[k];
            if (d.piece == ourKing && d.from != SQ_NONE && d.to != SQ_NONE &&
                (orientation(persp, d.from) != orientation(persp, d.to) ||
                 kingBucket(*active, persp, d.from) != kingBucket(*active, persp, d.to))) {
                refresh(stack[top], persp, pos);
                return;
            }
        }
        --i;
        if (stack[i].computed[persp])
            break;
    }

    for (int j = i + 1; j <= top; ++j) {
        const DirtyPieces& dp = dirty[j];
        int adds[4], subs[4];
        int nAdd = 0, nSub = 0;
        for (int k = 0; k < dp.n; ++k) {
            const DirtyPiece& d = dp.d[k];
            if (d.to != SQ_NONE)
                adds[nAdd++] = featureIndex(persp, orient, bucket, d.piece, d.to);
            if (d.from != SQ_NONE)
                subs[nSub++] = featureIndex(persp, orient, bucket, d.piece, d.from);
        }
        applyFeatures(*active, stack[j].v[persp], stack[j - 1].v[persp], adds, nAdd, subs, nSub);
        stack[j].computed[persp] = true;
    }
}

int Evaluator::evaluate(const Position& pos) {
    update(WHITE, pos);
    update(BLACK, pos);
    const Accumulator& a = stack[top];
    const Color us = pos.side();
    return forward(*active, a.v[us], a.v[~us], outputBucket(pos));
}

int Evaluator::evaluateScratch(const Position& pos) const {
    const Network& nn = chosen ? *chosen : *network;
    alignas(64) i16 us[HL];
    alignas(64) i16 them[HL];
    computeFromScratch(nn, us, pos.side(), pos);
    computeFromScratch(nn, them, ~pos.side(), pos);
    return forward(nn, us, them, outputBucket(pos));
}

}  // namespace nnue
