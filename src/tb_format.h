#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace tb {
constexpr int HeaderSize = 8;
constexpr char Magic[] = "RPSDTM1";
constexpr int Draw = 255;
inline int transpose(int s) { return s % 9 * 9 + s / 9; }
inline int triangle(int s) {
    int y = s / 9;
    return y * (y + 1) / 2 + s % 9;
}

struct Layout {
    int n = 0, flip = 0;
    std::array<int,4> order{}, types{};
    std::string name;

    // Keep equal pieces labelled during generation. Their solved values are
    // invariant under relabelling, so any stable order is valid for a probe.
    Layout() = default;
    Layout(const int *pieces, int count) : n(count) {
        types.fill(9);
        for (int rev = 0; rev < 2; rev++) for (int rot = 0; rot < 3; rot++) {
            std::array<int,4> ids{}, permutation{0,1,2,3}, candidate{};
            for (int i = 0; i < n; i++)
                ids[i] = 3 * ((pieces[i] / 3) ^ rev) + (pieces[i] % 3 + rot) % 3;
            std::stable_sort(permutation.begin(), permutation.begin()+n,
                [&](int a, int b){ return ids[a] < ids[b]; });
            for (int i = 0; i < n; i++) candidate[i] = ids[permutation[i]];
            if (candidate < types) {
                types = candidate;
                order = permutation;
                flip = rev;
            }
        }
        for (int i = 0; i < n; i++) name += "RPSrps"[types[i]];
    }
    std::string file() const {
        // Digits distinguish piece colors on case-insensitive filesystems.
        std::string path = "build/endgames/v1_";
        for (int i = 0; i < n; i++) path += char('0' + types[i]);
        return path + ".dtm";
    }
    int size() const {
        int total = 45 * 2;
        for (int i = 1; i < n; i++) total *= 81;
        return total;
    }
    int index(const int *squares, int stm) const {
        int first = squares[order[0]];
        if (flip) first = 80 - first;
        bool reflect = first % 9 > first / 9;
        int idx = triangle(reflect ? transpose(first) : first);
        for (int i = 1; i < n; i++) {
            int s = squares[order[i]];
            if (flip) s = 80 - s;
            if (reflect) s = transpose(s);
            if (i == n-1) idx = idx * 2 + (stm ^ flip);
            idx = idx * 81 + s;
        }
        return idx;
    }
};
}
