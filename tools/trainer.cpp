// Tidewater NNUE trainer (original). Network: 768 -> H (shared weights, two perspectives)
// -> SCReLU -> 1. Target = lambda * sigmoid(score/K) + (1 - lambda) * result. MSE loss, Adam.
// Build: g++ -O3 -march=native -std=c++20 -pthread tools/trainer.cpp -o trainer
// Usage: trainer --train a.bin b.bin ... --val v.bin --epochs 12 --out net.nnue [--lambda 0.7]
#include <algorithm>
#include <atomic>
#include <barrier>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../src/packed.h"

#ifndef TW_NNUE_KB
#define TW_NNUE_KB 1
#endif
constexpr int KB = TW_NNUE_KB;  // king input buckets (1 = plain 768, 4 = mirrored 4-bucket layout)
static_assert(KB == 1 || KB == 4, "supported king bucket layouts: 1, 4");
constexpr int IN = 768 * KB;
#ifndef TW_NNUE_HIDDEN
#define TW_NNUE_HIDDEN 256
#endif
constexpr int H = TW_NNUE_HIDDEN;
constexpr int NB = 8;  // output buckets by piece count
static inline int bucket_of(const PackedPos& p) { return (__builtin_popcountll(p.occ) - 2) / 4; }
constexpr float QA = 255.0f;
// Output weights are exported at scale g_qb (64 or 128). The engine always divides by QA*64, so
// the file's output-scale field is K*64/g_qb. |W2| <= 127/g_qb keeps the engine's int16 product
// v*(v*w) exact (v <= QA = 255).
static int g_qb = 128;
constexpr float WCLIP = 1.98f;
static float g_w2clip = 127.0f / 128.0f;

// With KB > 1, W1 carries 768 extra "factoriser" rows (shared by all king buckets). They are used
// only with --factor; the saved network holds the merged rows W1[b][f] + F[f].
constexpr int FROWS = KB > 1 ? 768 : 0;
constexpr int ROWS = IN + FROWS;
static bool g_factor = false;

struct Net {
    std::vector<float> w1, b1, w2, b2;
    Net() : w1(size_t(ROWS) * H), b1(H), w2(NB * 2 * H), b2(NB) {}
};

struct Grad {
    std::vector<float> w1, b1, w2, b2;
    double loss = 0;
    long n = 0;
    Grad() : w1(size_t(ROWS) * H, 0.f), b1(H, 0.f), w2(NB * 2 * H, 0.f), b2(NB, 0.f) {}
};

// merged (deployed) first-layer weight of input row f, unit i
static inline float eff_w1(const Net& net, int f, int i) {
    float w = net.w1[size_t(f) * H + i];
    if (FROWS) w += net.w1[size_t(IN + f % 768) * H + i];
    return std::clamp(w, -WCLIP, WCLIP);
}

static inline float sigmoidf(float x) { return 1.0f / (1.0f + std::exp(-x)); }

// same mapping as the engine (src/nnue.cpp kinfo/feature)
static inline int bucket_of_rel_king(int rk) {
    if (KB == 1) return 0;
    int r = rk >> 3, f = rk & 7;
    if (r == 0) return f <= 1 ? 0 : 1;
    return r == 1 ? 2 : 3;
}

static bool g_augment = false;  // --mirror: random left-right mirroring of training samples
static int g_sched = 0;          // --sched step (default: x0.3 at 60%, x0.1 at 85%) | cos (per batch, to 2%)

static int decode(const PackedPos& p, int feats[2][64], bool mirror = false) {
    int sqs[32], codes[32];
    int n = 0, ksq[2] = {0, 0};
    uint64_t occ = p.occ;
    while (occ && n < 32) {
        int sq = __builtin_ctzll(occ);
        occ &= occ - 1;
        int code = (p.pcs[n >> 1] >> ((n & 1) * 4)) & 15;
        if (mirror) sq ^= 7;
        if (code == 5) ksq[0] = sq;
        if (code == 11) ksq[1] = sq;
        sqs[n] = sq;
        codes[n] = code;
        n++;
    }
    for (int persp = 0; persp < 2; persp++) {
        int flip = persp == 0 ? 0 : 56;
        if (KB > 1 && ((ksq[persp] ^ flip) & 7) >= 4) flip ^= 7;
        int base = bucket_of_rel_king(ksq[persp] ^ flip) * 768;
        for (int k = 0; k < n; k++) {
            int color = codes[k] >= 6 ? 1 : 0;
            int type = codes[k] >= 6 ? codes[k] - 6 : codes[k];
            feats[persp][k] = base + (color != persp) * 384 + type * 64 + (sqs[k] ^ flip);
        }
    }
    return n;
}

// A king with a rook on its castling squares may still castle: mirroring would change the position's
// meaning (the network sees no castling rights), so such samples are never mirrored.
static bool can_mirror(const PackedPos& p) {
    int n = 0;
    uint64_t occ = p.occ;
    bool wk = false, bk = false, wr = false, br = false;
    while (occ && n < 32) {
        int sq = __builtin_ctzll(occ);
        occ &= occ - 1;
        int code = (p.pcs[n >> 1] >> ((n & 1) * 4)) & 15;
        if (code == 5 && sq == 4) wk = true;
        if (code == 11 && sq == 60) bk = true;
        if (code == 3 && (sq == 0 || sq == 7)) wr = true;
        if (code == 9 && (sq == 56 || sq == 63)) br = true;
        n++;
    }
    return !(wk && wr) && !(bk && br);
}

static inline uint64_t mix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

// training feature list: bucket rows plus (with --factor) the shared factoriser rows
static int decode_train(const PackedPos& p, int feats[2][64], bool mirror) {
    int n = decode(p, feats, mirror);
    if (FROWS && g_factor) {
        for (int persp = 0; persp < 2; persp++)
            for (int k = 0; k < n; k++) feats[persp][n + k] = IN + feats[persp][k] % 768;
        return 2 * n;
    }
    return n;
}

struct Config {
    float lambda = 0.7f;
    float K = 400.0f;
    float lr = 0.001f;
    int epochs = 12;
    int batch = 16384;
    int threads = 20;
    std::string out = "net.nnue";
    std::string init;  // optional float checkpoint to start from
};

static float target_of(const PackedPos& p, const Config& c) {
    float s = p.stm == 0 ? p.score : -p.score;
    float r = p.result / 2.0f;
    if (p.stm == 1) r = 1.0f - r;
    return c.lambda * sigmoidf(s / c.K) + (1.0f - c.lambda) * r;
}

// forward + optional backward for one sample; returns loss
static float run_sample(const Net& net, const PackedPos& p, const Config& cfg, Grad* g, bool mirror = false) {
    int feats[2][64];
    int n = decode_train(p, feats, mirror);
    int us = p.stm, them = 1 - p.stm;
    alignas(64) float acc[2][H];
    for (int i = 0; i < H; i++) acc[0][i] = acc[1][i] = net.b1[i];
    for (int k = 0; k < n; k++) {
        const float* wu = &net.w1[size_t(feats[us][k]) * H];
        const float* wt = &net.w1[size_t(feats[them][k]) * H];
        for (int i = 0; i < H; i++) {
            acc[0][i] += wu[i];
            acc[1][i] += wt[i];
        }
    }
    const int bk = bucket_of(p);
    const float* w2 = &net.w2[bk * 2 * H];
    float y = net.b2[bk];
    alignas(64) float h[2][H];
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < H; i++) {
            float a = std::clamp(acc[s][i], 0.0f, 1.0f);
            h[s][i] = a * a;
            y += h[s][i] * w2[s * H + i];
        }
    float pr = sigmoidf(y);
    float t = target_of(p, cfg);
    float err = pr - t;
    if (g) {
        float gy = 2.0f * err * pr * (1.0f - pr);
        g->b2[bk] += gy;
        float* gw2 = &g->w2[bk * 2 * H];
        alignas(64) float da[2][H];
        for (int s = 0; s < 2; s++)
            for (int i = 0; i < H; i++) {
                gw2[s * H + i] += gy * h[s][i];
                float a = acc[s][i];
                da[s][i] = (a > 0.0f && a < 1.0f) ? gy * w2[s * H + i] * 2.0f * a : 0.0f;
            }
        for (int i = 0; i < H; i++) g->b1[i] += da[0][i] + da[1][i];
        for (int k = 0; k < n; k++) {
            float* gu = &g->w1[size_t(feats[us][k]) * H];
            float* gt = &g->w1[size_t(feats[them][k]) * H];
            for (int i = 0; i < H; i++) {
                gu[i] += da[0][i];
                gt[i] += da[1][i];
            }
        }
    }
    return err * err;
}

static std::vector<PackedPos> load(const std::vector<std::string>& files) {
    std::vector<PackedPos> data;
    {  // reserve once: avoids a 2x peak while growing a multi-GB buffer
        size_t total = 0;
        for (auto& f : files) {
            FILE* fp = std::fopen(f.c_str(), "rb");
            if (!fp) continue;
            std::fseek(fp, 0, SEEK_END);
            total += size_t(std::ftell(fp)) / sizeof(PackedPos);
            std::fclose(fp);
        }
        data.reserve(total);
    }
    for (auto& f : files) {
        FILE* fp = std::fopen(f.c_str(), "rb");
        if (!fp) { std::printf("cannot open %s\n", f.c_str()); continue; }
        std::fseek(fp, 0, SEEK_END);
        long sz = std::ftell(fp);
        std::fseek(fp, 0, SEEK_SET);
        size_t n = size_t(sz) / sizeof(PackedPos);
        size_t old = data.size();
        data.resize(old + n);
        size_t got = std::fread(&data[old], sizeof(PackedPos), n, fp);
        data.resize(old + got);
        std::fclose(fp);
    }
    return data;
}

static int g_out_scale = 400;
static void save_quantised(const Net& net, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::printf("cannot write %s\n", path.c_str()); return; }
    std::fwrite(KB == 1 ? "TWN3" : "TWN4", 1, 4, f);
    uint32_t hh = H, nb = NB, sc = uint32_t(g_out_scale * 64 / g_qb), kb = KB;
    std::fwrite(&hh, 4, 1, f);
    std::fwrite(&nb, 4, 1, f);
    std::fwrite(&sc, 4, 1, f);
    if (KB > 1) std::fwrite(&kb, 4, 1, f);
    std::vector<int16_t> w1(IN * H), b1(H), w2(NB * 2 * H);
    std::vector<int32_t> b2(NB);
    for (int f = 0; f < IN; f++)
        for (int i = 0; i < H; i++) w1[size_t(f) * H + i] = int16_t(std::lround(eff_w1(net, f, i) * QA));
    for (int i = 0; i < H; i++) b1[i] = int16_t(std::lround(net.b1[i] * QA));
    for (int i = 0; i < NB * 2 * H; i++) w2[i] = int16_t(std::lround(std::clamp(net.w2[i], -g_w2clip, g_w2clip) * g_qb));
    for (int i = 0; i < NB; i++) b2[i] = int32_t(std::lround(net.b2[i] * QA * g_qb));
    std::fwrite(w1.data(), 2, w1.size(), f);
    std::fwrite(b1.data(), 2, b1.size(), f);
    std::fwrite(w2.data(), 2, w2.size(), f);
    std::fwrite(b2.data(), 4, b2.size(), f);
    std::fclose(f);
}

static void save_float(const Net& net, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fwrite(net.w1.data(), 4, net.w1.size(), f);
    std::fwrite(net.b1.data(), 4, net.b1.size(), f);
    std::fwrite(net.w2.data(), 4, net.w2.size(), f);
    std::fwrite(net.b2.data(), 4, net.b2.size(), f);
    std::fclose(f);
}

static bool load_float(Net& net, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    bool ok = std::fread(net.w1.data(), 4, net.w1.size(), f) == net.w1.size();
    ok = ok && std::fread(net.b1.data(), 4, net.b1.size(), f) == net.b1.size();
    ok = ok && std::fread(net.w2.data(), 4, net.w2.size(), f) == net.w2.size();
    ok = ok && std::fread(net.b2.data(), 4, net.b2.size(), f) == net.b2.size();
    std::fclose(f);
    return ok;
}

// quantised reference inference (same arithmetic as the engine) for verification
static int quant_eval(const Net& net, const PackedPos& p) {
    int feats[2][64];
    int n = decode(p, feats);
    int us = p.stm, them = 1 - p.stm;
    int acc[2][H];
    for (int i = 0; i < H; i++) acc[0][i] = acc[1][i] = int(std::lround(net.b1[i] * QA));
    for (int k = 0; k < n; k++)
        for (int i = 0; i < H; i++) {
            acc[0][i] += int(std::lround(eff_w1(net, feats[us][k], i) * QA));
            acc[1][i] += int(std::lround(eff_w1(net, feats[them][k], i) * QA));
        }
    const int bk = bucket_of(p);
    int64_t sum = 0;
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < H; i++) {
            int v = std::clamp(acc[s][i], 0, int(QA));
            sum += int64_t(v) * v * int(std::lround(std::clamp(net.w2[bk * 2 * H + s * H + i], -g_w2clip, g_w2clip) * g_qb));
        }
    int64_t out = sum / int64_t(QA) + int64_t(std::lround(net.b2[bk] * QA * g_qb));
    return int(out * int64_t(g_out_scale * 64 / g_qb) / int64_t(QA * 64));
}

int main(int argc, char** argv) {
    Config cfg;
    std::vector<std::string> train, val;
    std::vector<std::string>* cur = nullptr;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--train") cur = &train;
        else if (a == "--val") cur = &val;
        else if (a == "--epochs") { cfg.epochs = std::atoi(argv[++i]); cur = nullptr; }
        else if (a == "--lambda") { cfg.lambda = std::atof(argv[++i]); cur = nullptr; }
        else if (a == "--lr") { cfg.lr = std::atof(argv[++i]); cur = nullptr; }
        else if (a == "--threads") { cfg.threads = std::atoi(argv[++i]); cur = nullptr; }
        else if (a == "--batch") { cfg.batch = std::atoi(argv[++i]); cur = nullptr; }
        else if (a == "--out") { cfg.out = argv[++i]; cur = nullptr; }
        else if (a == "--init") { cfg.init = argv[++i]; cur = nullptr; }
        else if (a == "--K") { cfg.K = std::atof(argv[++i]); cur = nullptr; }
        else if (a == "--factor") { g_factor = true; cur = nullptr; }
        else if (a == "--mirror") { g_augment = true; cur = nullptr; }
        else if (a == "--qb") { g_qb = std::atoi(argv[++i]); cur = nullptr; }
        else if (a == "--sched") { g_sched = std::string(argv[++i]) == "cos" ? 1 : 0; cur = nullptr; }
        else if (cur) cur->push_back(a);
    }
    g_out_scale = int(cfg.K);
    if (g_qb != 64 && g_qb != 128) { std::printf("--qb must be 64 or 128\n"); return 1; }
    if ((g_out_scale * 64) % g_qb) { std::printf("K*64 must be divisible by qb\n"); return 1; }
    g_w2clip = std::min(WCLIP, 127.0f / g_qb);
    std::printf("output quantisation: W2 x%d, |W2| <= %.4f, file scale %d\n", g_qb, g_w2clip, g_out_scale * 64 / g_qb);
    auto t0 = std::chrono::steady_clock::now();
    auto secs = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    std::vector<PackedPos> data = load(train), vdata = load(val);
    std::printf("loaded %zu train, %zu val positions in %.1fs\n", data.size(), vdata.size(), secs());
    if (data.empty()) return 1;
    // result statistics + K fit (diagnostic)
    {
        double bestK = 0, bestE = 1e9;
        for (double K = 150; K <= 700; K += 25) {
            double e = 0;
            size_t cnt = 0;
            for (size_t i = 0; i < data.size(); i += 97) {
                const PackedPos& p = data[i];
                double s = p.score;  // white pov
                double r = p.result / 2.0;
                double pr = 1.0 / (1.0 + std::exp(-s / K));
                e += (pr - r) * (pr - r);
                cnt++;
            }
            e /= cnt;
            if (e < bestE) { bestE = e; bestK = K; }
        }
        std::printf("best-fit K (score->result) = %.0f (mse %.5f); using K = %.0f, lambda = %.2f\n", bestK, bestE, cfg.K, cfg.lambda);
    }

    Net net;
    std::mt19937_64 rng(12345);
    if (!cfg.init.empty() && load_float(net, cfg.init)) {
        std::printf("initialised from %s\n", cfg.init.c_str());
    } else {
        std::normal_distribution<float> n1(0.0f, std::sqrt(1.0f / 32.0f) * 0.5f);
        for (size_t i = 0; i < size_t(IN) * H; i++) net.w1[i] = n1(rng);
        for (size_t i = size_t(IN) * H; i < net.w1.size(); i++) net.w1[i] = 0.0f;
        for (auto& b : net.b1) b = 0.05f;
        std::normal_distribution<float> n2(0.0f, std::sqrt(1.0f / (2 * H)));
        for (auto& w : net.w2) w = n2(rng);
        for (auto& b : net.b2) b = 0;
    }
    // Adam state
    std::vector<float> mW1(size_t(ROWS) * H, 0), vW1(size_t(ROWS) * H, 0), mB1(H, 0), vB1(H, 0), mW2(NB * 2 * H, 0), vW2(NB * 2 * H, 0);
    std::vector<float> mB2(NB, 0), vB2(NB, 0);
    const float beta1 = 0.9f, beta2 = 0.999f, eps = 1e-8f;
    long step = 0;

    int T = std::max(1, cfg.threads);
    std::vector<Grad> grads(T);
    size_t nbatches = data.size() / cfg.batch;
    for (int epoch = 0; epoch < cfg.epochs; epoch++) {
        double tEpoch = secs();
        std::shuffle(data.begin(), data.end(), rng);
        float lr = cfg.lr;
        double frac = double(epoch) / cfg.epochs;
        if (frac >= 0.85) lr *= 0.1f;
        else if (frac >= 0.6) lr *= 0.3f;
        double epochLoss = 0;
        long epochN = 0;
        for (size_t b = 0; b < nbatches; b++) {
            size_t base = b * cfg.batch;
            std::vector<std::thread> th;
            for (int t = 0; t < T; t++) {
                th.emplace_back([&, t]() {
                    Grad& g = grads[t];
                    std::fill(g.w1.begin(), g.w1.end(), 0.f);
                    std::fill(g.b1.begin(), g.b1.end(), 0.f);
                    std::fill(g.w2.begin(), g.w2.end(), 0.f);
                    std::fill(g.b2.begin(), g.b2.end(), 0.f);
                    g.loss = 0;
                    g.n = 0;
                    size_t lo = base + size_t(cfg.batch) * t / T, hi = base + size_t(cfg.batch) * (t + 1) / T;
                    for (size_t i = lo; i < hi; i++) {
                        bool mir = g_augment && (mix64(i * 1315423911ull + epoch) & 1) && can_mirror(data[i]);
                        g.loss += run_sample(net, data[i], cfg, &g, mir);
                        g.n++;
                    }
                });
            }
            for (auto& x : th) x.join();
            th.clear();
            step++;
            if (g_sched == 1) {
                double prog = (epoch + double(b) / nbatches) / cfg.epochs;
                lr = cfg.lr * float(0.02 + 0.98 * 0.5 * (1.0 + std::cos(3.14159265358979 * prog)));
            }
            float bc1 = 1.0f - std::pow(beta1, float(step)), bc2 = 1.0f - std::pow(beta2, float(step));
            float scale = 1.0f / cfg.batch;
            // reduce + Adam on W1 in parallel row slices
            for (int t = 0; t < T; t++) {
                th.emplace_back([&, t]() {
                    size_t lo = size_t(ROWS) * H * t / T, hi = size_t(ROWS) * H * (t + 1) / T;
                    for (size_t i = lo; i < hi; i++) {
                        float gsum = 0;
                        for (int k = 0; k < T; k++) gsum += grads[k].w1[i];
                        gsum *= scale;
                        mW1[i] = beta1 * mW1[i] + (1 - beta1) * gsum;
                        vW1[i] = beta2 * vW1[i] + (1 - beta2) * gsum * gsum;
                        float w = net.w1[i] - lr * (mW1[i] / bc1) / (std::sqrt(vW1[i] / bc2) + eps);
                        net.w1[i] = std::clamp(w, -WCLIP, WCLIP);
                    }
                });
            }
            for (auto& x : th) x.join();
            for (int i = 0; i < H; i++) {
                float gsum = 0;
                for (int k = 0; k < T; k++) gsum += grads[k].b1[i];
                gsum *= scale;
                mB1[i] = beta1 * mB1[i] + (1 - beta1) * gsum;
                vB1[i] = beta2 * vB1[i] + (1 - beta2) * gsum * gsum;
                net.b1[i] = std::clamp(net.b1[i] - lr * (mB1[i] / bc1) / (std::sqrt(vB1[i] / bc2) + eps), -WCLIP, WCLIP);
            }
            for (int i = 0; i < NB * 2 * H; i++) {
                float gsum = 0;
                for (int k = 0; k < T; k++) gsum += grads[k].w2[i];
                gsum *= scale;
                mW2[i] = beta1 * mW2[i] + (1 - beta1) * gsum;
                vW2[i] = beta2 * vW2[i] + (1 - beta2) * gsum * gsum;
                net.w2[i] = std::clamp(net.w2[i] - lr * (mW2[i] / bc1) / (std::sqrt(vW2[i] / bc2) + eps), -g_w2clip, g_w2clip);
            }
            for (int i = 0; i < NB; i++) {
                float gsum = 0;
                for (int k = 0; k < T; k++) gsum += grads[k].b2[i];
                gsum *= scale;
                mB2[i] = beta1 * mB2[i] + (1 - beta1) * gsum;
                vB2[i] = beta2 * vB2[i] + (1 - beta2) * gsum * gsum;
                net.b2[i] -= lr * (mB2[i] / bc1) / (std::sqrt(vB2[i] / bc2) + eps);
            }
            for (int k = 0; k < T; k++) { epochLoss += grads[k].loss; epochN += grads[k].n; }
            if (b % 500 == 0)
                std::printf("  epoch %d batch %zu/%zu loss %.6f (%.0fs)\n", epoch, b, nbatches, epochLoss / std::max(1L, epochN), secs());
        }
        // validation
        double vloss = 0;
        if (!vdata.empty()) {
            std::vector<double> part(T, 0);
            std::vector<std::thread> th;
            for (int t = 0; t < T; t++)
                th.emplace_back([&, t]() {
                    size_t lo = vdata.size() * t / T, hi = vdata.size() * (t + 1) / T;
                    for (size_t i = lo; i < hi; i++) part[t] += run_sample(net, vdata[i], cfg, nullptr);
                });
            for (auto& x : th) x.join();
            for (double x : part) vloss += x;
            vloss /= vdata.size();
        }
        std::printf("epoch %d lr %.5f train loss %.6f val loss %.6f time %.0fs (epoch %.0fs)\n", epoch, lr,
                    epochLoss / std::max(1L, epochN), vloss, secs(), secs() - tEpoch);
        std::fflush(stdout);
        save_float(net, cfg.out + ".float");
        save_quantised(net, cfg.out);
    }
    save_quantised(net, cfg.out);  // (also covers --epochs 0 re-export of a float checkpoint)
    // quantisation check on a few positions
    {
        double maxd = 0, sumd = 0, sumabs = 0;
        size_t cnt = 0;
        for (size_t i = 0; i < std::min<size_t>(2000, vdata.empty() ? data.size() : vdata.size()); i++) {
            const PackedPos& p = vdata.empty() ? data[i] : vdata[i];
            // float eval in cp
            int feats[2][64];
            int n = decode(p, feats);
            float y = 0;
            {
                int us = p.stm, them = 1 - p.stm;
                float acc[2][H];
                for (int j = 0; j < H; j++) acc[0][j] = acc[1][j] = net.b1[j];
                for (int k = 0; k < n; k++)
                    for (int j = 0; j < H; j++) {
                        acc[0][j] += eff_w1(net, feats[us][k], j);
                        acc[1][j] += eff_w1(net, feats[them][k], j);
                    }
                const int bk = bucket_of(p);
                y = net.b2[bk];
                for (int s = 0; s < 2; s++)
                    for (int j = 0; j < H; j++) {
                        float a = std::clamp(acc[s][j], 0.f, 1.f);
                        y += a * a * net.w2[bk * 2 * H + s * H + j];
                    }
            }
            double d = std::abs(y * g_out_scale - quant_eval(net, p));
            maxd = std::max(maxd, d);
            sumd += d;
            sumabs += std::abs(y * g_out_scale);
            cnt++;
        }
        std::printf("quantisation: max |float - int| = %.1f cp, mean %.2f cp (mean |eval| %.0f cp, %zu positions)\n", maxd,
                    sumd / std::max<size_t>(1, cnt), sumabs / std::max<size_t>(1, cnt), cnt);
        // dump reference quantised evals for engine cross-check
        FILE* rf = std::fopen((cfg.out + ".ref.txt").c_str(), "w");
        if (rf) {
            const std::vector<PackedPos>& src = vdata.empty() ? data : vdata;
            for (size_t i = 0; i < std::min<size_t>(200, src.size()); i++) std::fprintf(rf, "%d\n", quant_eval(net, src[i]));
            std::fclose(rf);
        }
    }
    std::printf("saved %s (%.0fs)\n", cfg.out.c_str(), secs());
    return 0;
}
