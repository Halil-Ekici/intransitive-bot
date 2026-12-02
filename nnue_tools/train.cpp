#include "network_format.h"
#include <barrier>
#include <charconv>
#include <chrono>
#include <deque>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <string_view>
#include <thread>

namespace {
using std::string_view;
struct Options {
    int epochs = 8, batch = 256, hidden = 256, threads = 4;
    float lr = 0.001f, lambda = 0.7f, k = 200;
    bool explicitWidth = false;
    std::string prefix = "trained", init;
    std::vector<std::string> files;
};
template<class T>
bool number(string_view s, T &out) {
    if (s.empty()) return false;
    auto r = std::from_chars(s.data(), s.data() + s.size(), out);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size() && std::isfinite(out);
}
template<class T>
void optionNumber(string_view name, string_view s, T &out) {
    if (!number(s, out)) throw std::runtime_error("invalid value for " + std::string(name));
}
Options options(int argc, char **argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        string_view key = argv[i];
        if (!key.starts_with("--")) { o.files.emplace_back(key); continue; }
        if (++i == argc) throw std::runtime_error("missing value for " + std::string(key));
        string_view val = argv[i];
        if (key == "--epochs") optionNumber(key, val, o.epochs);
        else if (key == "--batch") optionNumber(key, val, o.batch);
        else if (key == "--lr") optionNumber(key, val, o.lr);
        else if (key == "--lambda") optionNumber(key, val, o.lambda);
        else if (key == "--K") optionNumber(key, val, o.k);
        else if (key == "--hidden") { optionNumber(key, val, o.hidden); o.explicitWidth = true; }
        else if (key == "--threads") optionNumber(key, val, o.threads);
        else if (key == "--out") o.prefix = val;
        else if (key == "--init") o.init = val;
        else throw std::runtime_error("unknown option " + std::string(key));
    }
    if (o.files.empty() || o.epochs < 1 || o.batch < 1 || o.lr <= 0 ||
        o.k <= 0 || o.lambda < 0 || o.lambda > 1 || o.hidden < 1 ||
        o.hidden > net::maxHidden || o.threads < 1 || o.threads > 6 || o.prefix.empty())
        throw std::runtime_error("usage: train DATA... [--epochs E --batch B --lr LR --lambda L --K K --hidden 1..1024 --threads 1..6 --out PREFIX --init FILE]");
    return o;
}
float sigmoid(float x) { return 1.f / (1.f + std::exp(-x)); }
struct Row {
    float target;
    float base;  // linear eval (cp, side to move) added to the network output
    uint16_t features[20];
    uint8_t count;
};
static_assert(sizeof(Row) == 52);
string_view trim(string_view s) {
    size_t begin = s.find_first_not_of(" \t\r\n");
    if (begin == s.npos) return {};
    return s.substr(begin, s.find_last_not_of(" \t\r\n") + 1 - begin);
}
string_view take(string_view &s, char sep) {
    size_t n = s.find(sep);
    string_view result = s.substr(0, n);
    s = n == s.npos ? string_view{} : s.substr(n + 1);
    return result;
}
string_view token(string_view &s) {
    s = trim(s);
    size_t n = s.find_first_of(" \t");
    auto result = s.substr(0, n);
    s = n == s.npos ? string_view{} : trim(s.substr(n));
    return result;
}
bool parse(string_view line, const Options &o, Row &row) {
    auto fen = take(line, ';');
    auto scoreText = trim(take(line, ';'));
    float score, result, base = 0;
    auto resultText = trim(take(line, ';'));
    if (!number(scoreText, score) || std::abs(score) >= 29000 ||
        !number(resultText, result) || (result != 0 && result != .5f && result != 1))
        return false;
    if (!trim(line).empty() && !number(trim(line), base)) return false;
    row.base = base;
    auto board = token(fen), side = token(fen);
    int rule = 0;
    if ((side != "b" && side != "r") || (!fen.empty() && (!number(fen, rule) || rule < 0)))
        return false;
    int stm = side == "r", rank = 0, file = 0;
    row.count = 0;
    for (char ch : board) {
        if (ch == '/') {
            if (file != 9 || rank == 8) return false;
            ++rank;
            file = 0;
        } else if (ch >= '1' && ch <= '9') {
            file += ch - '0';
            if (file > 9) return false;
        } else {
            size_t piece = string_view("RPSrps").find(ch);
            if (piece == string_view::npos || file >= 9 || row.count >= 20) return false;
            row.features[row.count++] = net::feature(stm, int(piece / 3), int(piece % 3), rank * 9 + file);
            ++file;
        }
    }
    if (rank != 8 || file != 9) return false;
    row.target = o.lambda * (stm ? 1 - result : result) + (1 - o.lambda) * sigmoid(score / o.k);
    return true;
}
struct Data {
    std::vector<Row> rows;
    std::vector<uint32_t> train, valid;
    explicit Data(const Options &o) {
        for (const auto &file : o.files) {
            std::ifstream in(file);
            if (!in) throw std::runtime_error("cannot open " + file);
            size_t start = rows.size(), lineNumber = 0, skipped = 0;
            std::string line;
            while (std::getline(in, line)) {
                ++lineNumber;
                if (trim(line).empty()) continue;
                Row row{};
                if (!parse(line, o, row)) {
                    if (++skipped <= 3) std::cerr << file << ":" << lineNumber << ": invalid row\n";
                    continue;
                }
                if (rows.size() >= UINT32_MAX) throw std::runtime_error("too many rows");
                rows.push_back(row);
            }
            if (in.bad()) throw std::runtime_error("read error in " + file);
            size_t count = rows.size() - start;
            size_t hold = count < 2 ? 0 : std::max<size_t>(1, count / 10);
            for (size_t i = start; i < rows.size(); ++i)
                (i < rows.size() - hold ? train : valid).push_back(uint32_t(i));
            std::cout << file << " accepted=" << count << " skipped=" << skipped << "\n";
        }
        if (valid.empty() && train.size() >= 2) {
            valid.push_back(train.back());
            train.pop_back();
        }
        if (train.empty() || valid.empty()) throw std::runtime_error("need at least two usable rows");
    }
};

void initialize(net::Model &model) {
    std::mt19937 rng(42);
    std::normal_distribution<float> transformer(0, .075f), head(0, .08f);
    for (size_t i = 0; i < model.bias(); ++i) model.w[i] = transformer(rng);
    std::fill_n(model.w.data() + model.bias(), model.h, .25f);
    for (size_t i = model.head(); i + 1 < model.w.size(); ++i) model.w[i] = head(rng);
}
struct Worker {
    std::vector<float> gradient, activation, delta;
    double loss = 0;
    explicit Worker(const net::Model &model) : gradient(model.w.size()),
        activation(2 * model.h), delta(2 * model.h) {}
};
template<bool training>
void sample(const Row &row, const net::Model &model, float outputScale, Worker &ws) {
    int h = model.h;
    auto w = model.w.data();
    auto a = ws.activation.data();
    uint16_t other[20];
    for (int i = 0; i < row.count; ++i) other[i] = net::opposite(row.features[i]);
    float logit = model.w.back() + row.base / float(net::cp);
    for (int p = 0; p < 2; ++p) {
        const auto *indices = p ? other : row.features;
        float *side = a + p * h;
        std::copy_n(w + model.bias(), h, side);
        for (int i = 0; i < row.count; ++i) {
            const float *weights = w + indices[i] * h;
            for (int j = 0; j < h; ++j) side[j] += weights[j];
        }
        const float *head = w + model.head() + p * h;
        float sideSum = 0;
        for (int j = 0; j < h; ++j) {
            side[j] = std::clamp(side[j], 0.f, 1.f);
            sideSum += side[j] * head[j];
        }
        logit += sideSum;
    }
    float prediction = sigmoid(logit * outputScale);
    float error = prediction - row.target;
    ws.loss += double(error) * error;
    if constexpr (training) {
        float d = 2 * error * prediction * (1 - prediction) * outputScale;
        auto g = ws.gradient.data();
        ws.gradient.back() += d;
        for (int p = 0; p < 2; ++p) {
            int offset = p * h;
            auto delta = ws.delta.data() + offset;
            auto head = model.head() + offset;
            for (int j = 0; j < h; ++j) {
                float y = a[offset + j];
                g[head + j] += d * y;
                delta[j] = (y > 0 && y < 1) ? d * w[head + j] : 0;
                g[model.bias() + j] += delta[j];
            }
            const auto *indices = p ? other : row.features;
            for (int i = 0; i < row.count; ++i) {
                float *dest = g + indices[i] * h;
                for (int j = 0; j < h; ++j) dest[j] += delta[j];
            }
        }
    }
}
// The calling thread is worker zero. Barriers publish batch descriptors and
// ensure all workers finish reading weights before the optimizer changes them.
class Batches {
    const Data &data;
    net::Model &model;
    const Options &opt;
    std::vector<Worker> workers;
    std::barrier<> gate;
    std::vector<std::thread> pool;
    bool stop = false, training = true;
    size_t begin = 0, end = 0;
    void compute(int id) {
        auto &ws = workers[id];
        ws.loss = 0;
        size_t n = end - begin;
        size_t lo = begin + n * id / opt.threads, hi = begin + n * (id + 1) / opt.threads;
        float scale = net::cp / opt.k;
        if (training) {
            std::fill(ws.gradient.begin(), ws.gradient.end(), 0.f);
            for (size_t i = lo; i < hi; ++i) sample<true>(data.rows[data.train[i]], model, scale, ws);
        } else {
            for (size_t i = lo; i < hi; ++i) sample<false>(data.rows[data.valid[i]], model, scale, ws);
        }
    }
    void adam(float lr, size_t count) {
        ++model.steps;
        float corrected = lr * std::sqrt(1 - std::pow(.999, model.steps)) /
                               (1 - std::pow(.9, model.steps));
        auto &sum = workers.front().gradient;
        for (size_t t = 1; t < workers.size(); ++t)
            for (size_t j = 0; j < sum.size(); ++j) sum[j] += workers[t].gradient[j];
        float inv = 1.f / count;
        for (size_t j = 0; j < sum.size(); ++j) {
            float g = sum[j] * inv;
            auto &m = model.m[j], &v = model.v[j];
            m = .9f * m + .1f * g;
            v = .999f * v + .001f * g * g;
            float limit = j < model.head() ? 1.5f : (j + 1 == sum.size() ? 511.f : 7.99f);
            model.w[j] = std::clamp(model.w[j] - corrected * m / (std::sqrt(v) + 1e-8f), -limit, limit);
        }
    }
public:
    Batches(const Data &d, net::Model &m, const Options &o) :
        data(d), model(m), opt(o), gate(o.threads) {
        for (int id = 0; id < o.threads; ++id) workers.emplace_back(m);
        for (int id = 1; id < o.threads; ++id)
            pool.emplace_back([this, id] {
                for (;;) {
                    gate.arrive_and_wait();
                    if (stop) return;
                    compute(id);
                    gate.arrive_and_wait();
                }
            });
    }
    ~Batches() {
        stop = true;
        gate.arrive_and_wait();
        for (auto &t : pool) t.join();
    }
    double run(bool train, float lr) {
        training = train;
        size_t count = train ? data.train.size() : data.valid.size();
        double loss = 0;
        for (begin = 0; begin < count; begin = end) {
            end = train ? std::min(count, begin + opt.batch) : count;
            gate.arrive_and_wait();
            compute(0);
            gate.arrive_and_wait();
            for (const auto &ws : workers) loss += ws.loss;
            if (train) adam(lr, end - begin);
        }
        return loss / count;
    }
};
}

int main(int argc, char **argv) {
    try {
        Options o = options(argc, argv);
        net::Model model = o.init.empty() ? net::Model(o.hidden) : net::Model::load(o.init);
        if (o.explicitWidth && model.h != o.hidden) throw std::runtime_error("checkpoint width mismatch");
        if (o.init.empty()) initialize(model);
        Data data(o);
        double mean = 0, baseline = 0;
        for (auto i : data.train) mean += data.rows[i].target;
        mean /= data.train.size();
        for (auto i : data.valid) baseline += std::pow(data.rows[i].target - mean, 2);
        std::cout << std::fixed << std::setprecision(8) << "train=" << data.train.size()
                  << " valid=" << data.valid.size() << " training_mean=" << mean
                  << " validation_baseline=" << baseline / data.valid.size() << std::endl;
        Batches batches(data, model, o);
        for (int e = 0; e < o.epochs; ++e) {
            auto start = std::chrono::steady_clock::now();
            // Canonical order makes a resumed epoch reproduce the original shuffle.
            if (e != 0 || model.epochs != 0) std::sort(data.train.begin(), data.train.end());
            std::mt19937 rng(uint32_t(20261201 + model.epochs));
            std::shuffle(data.train.begin(), data.train.end(), rng);
            float lr = o.lr / std::sqrt(1.f + .25f * model.epochs);
            double train = batches.run(true, lr), valid = batches.run(false, lr);
            if (!std::isfinite(train) || !std::isfinite(valid)) throw std::runtime_error("nonfinite loss");
            ++model.epochs;
            std::cout << "epoch=" << model.epochs << " lr=" << lr << " train_mse=" << train
                      << " valid_mse=" << valid << " seconds="
                      << std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()
                      << std::endl;
        }
        model.save(o.prefix);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
