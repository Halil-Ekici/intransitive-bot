#include "nnue.h"
#include "network_format.h"
#include "rps.h"
#include <memory>
#ifdef __AVX2__
#include <immintrin.h>
#endif

namespace {
struct Weights {
    alignas(32) int16_t rows[net::inputs][NNUE_H];
    alignas(32) int16_t bias[NNUE_H];
    alignas(32) int16_t head[2][NNUE_H];
    int32_t outputBias;
};
Weights weights;

template<bool add>
void change(Accumulator &acc, int color, int type, int sq) {
    for (int c = 0; c < 2; ++c) {
        const auto &row = weights.rows[net::feature(c, color, type, sq)];
        for (int i = 0; i < NNUE_H; ++i)
            acc.v[c][i] += add ? row[i] : -row[i];
    }
}

int64_t dot(const int16_t *v, const int16_t *w) {
    int64_t sum = 0;
    int i = 0;
#ifdef __AVX2__
    // At most 8 pairs per lane before widening. This also covers width 1024.
    for (; i + 16 <= NNUE_H;) {
        int end = std::min(i + 128, NNUE_H - NNUE_H % 16);
        __m256i lanes = _mm256_setzero_si256();
        for (; i < end; i += 16) {
            auto a = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(v + i));
            a = _mm256_min_epi16(_mm256_max_epi16(a, _mm256_setzero_si256()),
                                 _mm256_set1_epi16(net::qa));
            auto b = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(w + i));
            lanes = _mm256_add_epi32(lanes, _mm256_madd_epi16(a, b));
        }
        alignas(32) int32_t parts[8];
        _mm256_store_si256(reinterpret_cast<__m256i *>(parts), lanes);
        for (int32_t part : parts) sum += part;
    }
#endif
    for (; i < NNUE_H; ++i)
        sum += std::clamp<int>(v[i], 0, net::qa) * int(w[i]);
    return sum;
}
}

bool nnueLoad(const char *path) {
    if (!path) return false;
    try {
        std::ifstream in(path, std::ios::binary);
        if (net::readHeader(in, net::quantMagic) != NNUE_H) return false;
        auto next = std::make_unique<Weights>();
        for (auto &row : next->rows) net::read(in, row, NNUE_H);
        net::read(in, next->bias, NNUE_H);
        for (auto &row : next->head) net::read(in, row, NNUE_H);
        net::read(in, &next->outputBias, 1);
        net::endOfFile(in);
        auto safe = [](const auto &row) {
            return std::all_of(std::begin(row), std::end(row),
                [](int v) { return std::abs(v) <= net::transformerLimit; });
        };
        for (const auto &row : next->rows) if (!safe(row)) return false;
        if (!safe(next->bias)) return false;
        weights = *next;
        return true;
    } catch (const std::exception &) { return false; }
}
void nnueAddPiece(Accumulator &acc, int color, int type, int sq) {
    change<true>(acc, color, type, sq);
}
void nnueRemovePiece(Accumulator &acc, int color, int type, int sq) {
    change<false>(acc, color, type, sq);
}
void nnueRefresh(const Position &p, Accumulator &acc) {
    for (auto &v : acc.v) std::copy_n(weights.bias, NNUE_H, v);
    for (int c = 0; c < 2; ++c)
        for (int t = 0; t < 3; ++t) {
            BB pieces = p.pc[c][t];
            while (pieces) nnueAddPiece(acc, c, t, poplsb(pieces));
        }
}
int nnueEvaluate(const Accumulator &acc, int stm) {
    int64_t sum = int64_t(weights.outputBias) + dot(acc.v[stm], weights.head[0])
                                            + dot(acc.v[stm ^ 1], weights.head[1]);
    constexpr int divisor = net::qa * net::qo / net::cp;
    return int((sum + (sum < 0 ? -divisor / 2 : divisor / 2)) / divisor);
}
