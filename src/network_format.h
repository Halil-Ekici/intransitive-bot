#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace net {
static_assert(std::endian::native == std::endian::little);
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
constexpr int inputs = 486, maxHidden = 1024;
constexpr int qa = 1024, qo = 4096, cp = 256;
constexpr int transformerLimit = 1536;
constexpr uint32_t version = 1;
constexpr std::array<char, 8> quantMagic{'I','N','T','R','N','N','Q','1'};
constexpr std::array<char, 8> floatMagic{'I','N','T','R','N','N','F','1'};

inline int feature(int perspective, int color, int type, int sq) {
    return ((perspective ^ color) * 3 + type) * 81 + (perspective ? 80 - sq : sq);
}
inline int opposite(int index) {
    return ((index / 81 + 3) % 6) * 81 + 80 - index % 81;
}
inline size_t parameterCount(int h) { return (inputs + 3) * h + 1; }
// Flat layout: transformer rows, transformer bias, two output rows, output bias.
template<class T>
void read(std::istream &in, T *p, size_t count) {
    if (!in.read(reinterpret_cast<char *>(p), count * sizeof(T)))
        throw std::runtime_error("missing or truncated network data");
}
template<class T>
void write(std::ostream &out, const T *p, size_t count) {
    if (!out.write(reinterpret_cast<const char *>(p), count * sizeof(T)))
        throw std::runtime_error("network write failed");
}
inline void endOfFile(std::istream &in) {
    if (in.peek() != std::char_traits<char>::eof() || in.bad())
        throw std::runtime_error("unexpected network length or read error");
}
inline void header(std::ostream &out, const std::array<char,8> &magic, int h) {
    const uint32_t fields[]{version, inputs, uint32_t(h), qa, qo, cp};
    write(out, magic.data(), magic.size());
    write(out, fields, 6);
}
inline int readHeader(std::istream &in, const std::array<char,8> &expected) {
    std::array<char,8> magic;
    uint32_t fields[6];
    read(in, magic.data(), magic.size());
    read(in, fields, 6);
    if (magic != expected || fields[0] != version || fields[1] != inputs ||
        fields[2] < 1 || fields[2] > maxHidden || fields[3] != qa ||
        fields[4] != qo || fields[5] != cp)
        throw std::runtime_error("incompatible network header");
    return int(fields[2]);
}
struct Model {
    int h;
    uint64_t epochs = 0, steps = 0;
    std::vector<float> w, m, v;
    explicit Model(int width) : h(width), w(parameterCount(width)), m(w.size()), v(w.size()) {}
    size_t bias() const { return inputs * h; }
    size_t head() const { return bias() + h; }
    static Model load(const std::string &path) {
        std::ifstream in(path, std::ios::binary);
        Model model(readHeader(in, floatMagic));
        read(in, &model.epochs, 1);
        read(in, &model.steps, 1);
        for (auto *vec : {&model.w, &model.m, &model.v}) {
            read(in, vec->data(), vec->size());
            for (float x : *vec)
                if (!std::isfinite(x) || (vec == &model.v && x < 0))
                    throw std::runtime_error("invalid checkpoint parameter");
        }
        endOfFile(in);
        return model;
    }
    void save(const std::string &prefix) const {
        std::vector<int16_t> q(w.size() - 1);
        for (size_t i = 0; i < q.size(); ++i) {
            bool transformer = i < head();
            float value = std::round(w[i] * (transformer ? qa : qo));
            int limit = transformer ? transformerLimit : 32767;
            if (!std::isfinite(value) || std::abs(value) > limit)
                throw std::runtime_error("weight outside export range");
            q[i] = int16_t(value);
        }
        double b = std::round(double(w.back()) * qa * qo);
        if (!std::isfinite(b) || std::abs(b) > INT32_MAX)
            throw std::runtime_error("output bias outside export range");
        int32_t qb = int32_t(b);
        std::ofstream fp(prefix + ".ckpt", std::ios::binary);
        header(fp, floatMagic, h);
        write(fp, &epochs, 1);
        write(fp, &steps, 1);
        for (const auto *vec : {&w, &m, &v}) write(fp, vec->data(), vec->size());
        fp.close();
        if (!fp) throw std::runtime_error("checkpoint close failed");
        std::ofstream out(prefix + ".nnue", std::ios::binary);
        header(out, quantMagic, h);
        write(out, q.data(), q.size());
        write(out, &qb, 1);
        out.close();
        if (!out) throw std::runtime_error("quantized file close failed");
    }
};
} // namespace net
