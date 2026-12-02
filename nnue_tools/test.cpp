#include "network_format.h"
#include "nnue.h"
#include "rps.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

namespace {
void require(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}
std::vector<Position> selectPositions(int argc, char **argv) {
    std::mt19937 rng(271828);
    std::vector<Position> positions;
    uint64_t seen = 0;
    for (int i = 3; i < argc; ++i) {
        std::ifstream in(argv[i]);
        require(in.good(), "could not open test data");
        std::string line;
        while (std::getline(in, line)) {
            auto delimiter = line.find(';');
            if (delimiter == line.npos || line.find(';', delimiter + 1) == line.npos) continue;
            Position p;
            if (!p.setFen(line.substr(0, delimiter)) || p.count(0) + p.count(1) > 20) continue;
            ++seen;
            if (positions.size() < 2000) positions.push_back(p);
            else {
                auto slot = std::uniform_int_distribution<uint64_t>(0, seen - 1)(rng);
                if (slot < positions.size()) positions[slot] = p;
            }
        }
        require(!in.bad(), "test data read failed");
    }
    require(!positions.empty(), "no test positions");
    return positions;
}
// Independent board-array oracle. Round checkpoint parameters directly and
// compare every accumulator lane, then independently reconstruct the integer head.
double reference(const Position &p, const net::Model &model, const Accumulator &acc) {
    double out = model.w.back();
    int64_t quant = std::llround(double(model.w.back()) * net::qa * net::qo);
    for (int c = 0; c < 2; ++c) {
        auto begin = model.w.begin() + model.bias();
        std::vector<float> a(begin, begin + NNUE_H);
        std::vector<int> q(NNUE_H);
        for (int j = 0; j < NNUE_H; ++j) q[j] = std::lround(a[j] * net::qa);
        for (int sq = 0; sq < 81; ++sq) {
            int piece = p.sq[sq];
            if (piece < 0) continue;
            int plane = piece % 3 + (piece / 3 == c ? 0 : 3);
            int square = c == BLUE ? sq : 9 * (8 - sq / 9) + 8 - sq % 9;
            auto w = model.w.data() + (81 * plane + square) * NNUE_H;
            for (int j = 0; j < NNUE_H; ++j) {
                a[j] += w[j];
                q[j] += std::lround(w[j] * net::qa);
            }
        }
        auto head = model.w.data() + model.head() + (p.stm == c ? 0 : NNUE_H);
        for (int j = 0; j < NNUE_H; ++j) {
            require(acc.v[c][j] == q[j], "accumulator differs from checkpoint oracle");
            out += std::clamp(a[j], 0.f, 1.f) * head[j];
            quant += int64_t(std::clamp(q[j], 0, net::qa)) * std::lround(head[j] * net::qo);
        }
    }
    require(nnueEvaluate(acc, p.stm) ==
            std::llround(double(quant) * net::cp / (net::qa * net::qo)), "integer head differs from oracle");
    return out * net::cp;
}
void verify(const Position &p, const Accumulator &inc) {
    Accumulator fresh;
    nnueRefresh(p, fresh);
    require(std::memcmp(inc.v, fresh.v, sizeof(inc.v)) == 0, "incremental accumulator mismatch");
}
struct Played {
    Move move;
    Undo undo;
};
void walks() {
    uint64_t plies = 0, captures = 0;
    std::mt19937 rng(2026);
    for (int game = 0; game < 100; ++game) {
        Position p;
        require(p.setFen(START_FEN), "invalid start FEN");
        Accumulator acc;
        nnueRefresh(p, acc);
        std::vector<Played> history;
        for (int ply = 0; ply < 240; ++ply) {
            Move moves[160];
            int count = p.genMoves(moves);
            if (!count) break;
            Move m = moves[std::uniform_int_distribution<int>(0, count - 1)(rng)];
            int from = mFrom(m), to = mTo(m), mover = p.sq[from], taken = p.sq[to];
            nnueRemovePiece(acc, p.stm, mover % 3, from);
            if (taken >= 0) {
                nnueRemovePiece(acc, taken / 3, taken % 3, to);
                ++captures;
            }
            nnueAddPiece(acc, p.stm, mover % 3, to);
            Undo u;
            p.makeMove(m, u);
            verify(p, acc);
            history.push_back({m, u});
            ++plies;
            if (gameResultAfter(p, m, taken >= 0, nullptr)) break;
        }
        while (!history.empty()) {
            auto [m, u] = history.back();
            history.pop_back();
            int from = mFrom(m), to = mTo(m), mover = p.sq[to];
            nnueRemovePiece(acc, mover / 3, mover % 3, to);
            nnueAddPiece(acc, mover / 3, mover % 3, from);
            if (u.captured >= 0) nnueAddPiece(acc, u.captured / 3, u.captured % 3, to);
            p.unmakeMove(m, u);
            verify(p, acc);
        }
        require(p.fen() == START_FEN, "unmake failed to return to start");
    }
    require(captures > 0, "random walks did not exercise captures");
    std::cout << "walks=100 make=" << plies << " unmake=" << plies << " captures=" << captures << "\n";
}
void benchmark(const std::vector<Position> &positions, const std::vector<Accumulator> &accs) {
    using clock = std::chrono::steady_clock;
    uint64_t calls = 0;
    int64_t checksum = 0;
    auto start = clock::now();
    double elapsed;
    do {
        for (int repeat = 0; repeat < 32; ++repeat)
            for (size_t i = 0; i < positions.size(); ++i)
                checksum += nnueEvaluate(accs[i], positions[i].stm);
        calls += 32 * positions.size();
        elapsed = std::chrono::duration<double>(clock::now() - start).count();
    } while (elapsed < 1.5);
    std::cout << "head_only_calls=" << calls << " seconds=" << elapsed << " evals_per_second="
              << std::fixed << std::setprecision(0) << calls / elapsed << " checksum=" << checksum << "\n";
}
}

int main(int argc, char **argv) {
    try {
        require(argc >= 4, "usage: test NETWORK.nnue CHECKPOINT.ckpt DATA...");
        initTables();
        auto model = net::Model::load(argv[2]);
        require(model.h == NNUE_H, "recompile with matching NNUE_HIDDEN");
        require(nnueLoad(argv[1]), "network load failed");
        auto positions = selectPositions(argc, argv);
        std::vector<Accumulator> accs(positions.size());
        double total = 0, peak = 0;
        size_t blue = 0;
        for (size_t i = 0; i < positions.size(); ++i) {
            const auto &p = positions[i];
            blue += p.stm == BLUE;
            nnueRefresh(p, accs[i]);
            double delta = std::abs(reference(p, model, accs[i]) - nnueEvaluate(accs[i], p.stm));
            total += delta;
            peak = std::max(peak, delta);
        }
        std::cout << std::fixed << std::setprecision(6) << "positions=" << positions.size()
                  << " blue_stm=" << blue << " red_stm=" << positions.size() - blue
                  << " mean_abs_cp=" << total / positions.size() << " max_abs_cp=" << peak << "\n";
        walks();
        benchmark(positions, accs);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
