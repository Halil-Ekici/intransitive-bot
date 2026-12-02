// Build and run from the engine root. The last piece's square is the bit
// dimension, so one OR propagates up to 81 quiet predecessors together.
#include "../src/rps.h"
#include "../src/tb_format.h"
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>

namespace {
using tb::Layout;
constexpr BB board = (BB(1) << 81) - 1;
constexpr BB fileA = board / 511; // 1 + 2^9 + ... + 2^72
inline BB neighbors(BB b) {
    BB horiz = ((b & ~fileA) >> 1) | ((b & ~(fileA << 8)) << 1);
    BB rows = horiz | b;
    return horiz | (rows << 9) | (rows >> 9);
}
struct Node {
    BB valid = 0;
    int adj[2][24]{};
    int count[2]{};
};
struct Values {
    BB loss[2]{}, escape[2]{}, extWin[2]{}, extEscape[2]{};
};
struct Event { int row, turn; BB mask; };
struct Capture {
    Layout layout;
    const uint8_t *data = nullptr;
    int index[4]{};
};
std::map<std::string,std::vector<uint8_t>> lower;

struct Solver {
    Layout mat;
    int n, lane, rows = 1;
    int stride[4]{};
    std::vector<Node> graph;
    std::vector<Values> v;
    std::vector<uint8_t> output;
    std::array<std::vector<Event>,255> events;
    Capture captures[4];
    int lastEvent = 0;

    explicit Solver(Layout m) : mat(m), n(m.n), lane(n-1), output(m.size(),tb::Draw) {
        for (int i = lane-1; i >= 0; i--) { stride[i] = rows; rows *= 81; }
        graph.resize(rows);
        v.resize(rows);
        for (int victim = 0; victim < n; victim++) {
            int ids[4], count = 0, colors = 0;
            auto &c = captures[victim];
            for (int i = 0; i < n; i++) if (i != victim) {
                c.index[count] = i;
                ids[count++] = mat.types[i];
                colors |= 1 << (mat.types[i] / 3);
            }
            if (colors != 3) continue;
            c.layout = Layout(ids,count);
            c.data = lower.at(c.layout.name).data();
        }
    }
    void initRow(int row) {
        Node &g = graph[row];
        int s[4]{};
        BB occupied = 0;
        const int *id = mat.types.data();
        for (int i = 0; i < lane; i++) {
            s[i] = row / stride[i] % 81;
            BB b = bit(s[i]);
            if ((b & occupied) || s[i] == enemyBase(id[i]/3)) return;
            occupied |= b;
        }
        int lc = id[lane]/3;
        BB valid = board & ~occupied & ~bit(enemyBase(lc));
        g.valid = valid;
        v[row].escape[0] = v[row].escape[1] = valid;
        uint8_t win[2][81], block[2][81]{};
        memset(win,tb::Draw,sizeof(win));
        auto external = [&](int c, int x, int child) {
            if (child != tb::Draw && !(child & 1)) {
                win[c][x] = std::min<int>(win[c][x],child+1);
                block[c][x] = tb::Draw;
            } else {
                int d = child == tb::Draw ? tb::Draw : child+1;
                if (d >= tb::Draw && child != tb::Draw) throw std::runtime_error("capture DTM overflow");
                block[c][x] = std::max<int>(block[c][x],d);
            }
        };
        auto capture = [&](int attacker,int victim,int x) {
            const auto &c = captures[victim];
            int who = id[attacker]/3, dest = victim == lane ? x : s[victim];
            if (!c.data || dest == enemyBase(who)) { external(who,x,0); return; }
            int small[4];
            for (int j = 0; j < n-1; j++) {
                int i = c.index[j];
                small[j] = i == attacker ? dest : i == lane ? x : s[i];
            }
            external(who,x,c.data[c.layout.index(small,who^1)]);
        };
        // Quiet fixed-piece successors. Base entry is handled separately.
        for (int i = 0; i < lane; i++) {
            int c = id[i]/3, goal = enemyBase(c);
            BB targets = KATT[s[i]] & ~occupied;
            if (targets & bit(goal)) {
                BB xs = valid & ~bit(goal);
                while (xs) external(c,poplsb(xs),0);
            }
            targets &= ~bit(goal);
            while (targets) {
                int to = poplsb(targets);
                g.adj[c][g.count[c]++] = row + (to-s[i])*stride[i];
            }
        }
        int goal = enemyBase(lc);
        if (!(occupied & bit(goal))) {
            BB xs = valid & KATT[goal];
            while (xs) external(lc,poplsb(xs),0);
        }
        for (int a = 0; a < n; a++) for (int b = 0; b < n; b++) {
            if (id[a]/3 == id[b]/3 || prey(id[a]%3) != id[b]%3) continue;
            BB xs = valid;
            if (a == lane || b == lane) xs &= KATT[s[a == lane ? b : a]];
            else if (!(KATT[s[a]] & bit(s[b]))) continue;
            while (xs) capture(a,b,poplsb(xs));
        }
        // External results change only at their exact distance threshold.
        for (int c = 0; c < 2; c++) {
            BB masks[255]{};
            int used[162], usedCount = 0;
            BB xs = valid;
            while (xs) {
                int x = poplsb(xs);
                int w = win[c][x], b = block[c][x];
                if (b) v[row].extEscape[c] |= bit(x);
                for (int d : {w,b}) if (d && d < tb::Draw) {
                    if (!masks[d]) used[usedCount++] = d;
                    masks[d] |= bit(x);
                }
            }
            for (int k = 0; k < usedCount; k++) {
                int d = used[k];
                events[d].push_back({row,c,masks[d]});
                lastEvent = std::max(lastEvent,d);
            }
        }
    }
    void run() {
        for (int row = 0; row < rows; row++) initRow(row);
        int stable = 0;
        for (int d = 0; ; d++) {
            if (d >= tb::Draw) throw std::runtime_error("DTM exceeds file format");
            bool odd = d & 1;
            for (const Event &e : events[d]) {
                if (odd) v[e.row].extWin[e.turn] |= e.mask;
                else v[e.row].extEscape[e.turn] &= ~e.mask;
            }
            bool changed = false;
            for (int row = 0; row < rows; row++) {
                const Node &g = graph[row];
                if (!g.valid) continue;
                auto &here = v[row];
                for (int c = 0; c < 2; c++) {
                    BB mask = odd ? here.extWin[c] : here.extEscape[c];
                    if (c == mat.types[lane]/3)
                        mask |= neighbors(odd ? here.loss[c^1] : here.escape[c^1]);
                    for (int k = 0; k < g.count[c]; k++) {
                        const auto &child = v[g.adj[c][k]];
                        mask |= odd ? child.loss[c^1] : child.escape[c^1];
                    }
                    BB delta;
                    if (odd) {
                        delta = here.escape[c] & mask;
                        here.escape[c] ^= delta;
                    } else {
                        delta = g.valid & ~mask & ~here.loss[c];
                        here.loss[c] |= delta;
                    }
                    if (!delta) continue;
                    changed = true;
                    int first = row / stride[0];
                    if (first % 9 > first / 9) continue;
                    int compact = triangleIndex(row,first);
                    auto *dst = &output[(compact*2+c)*81];
                    while (delta) dst[poplsb(delta)] = uint8_t(d);
                }
            }
            stable = changed ? 0 : stable+1;
            if (d >= lastEvent && stable >= 2) {
                printf("%s %d bytes, solved through ply %d\n",mat.name.c_str(),mat.size(),d-2);
                break;
            }
        }
    }
    int triangleIndex(int row,int first) const {
        return tb::triangle(first)*stride[0] + row%stride[0];
    }
};

void generate(const Layout &m) {
    std::string path = m.file();
    std::ifstream old(path,std::ios::binary | std::ios::ate);
    char header[tb::HeaderSize]{};
    if (old && old.tellg() == tb::HeaderSize + m.size()) {
        old.seekg(0); old.read(header,sizeof header);
        if (!memcmp(header,tb::Magic,sizeof header)) {
            if (m.n < 4) {
                auto &bytes = lower[m.name];
                bytes.resize(m.size());
                if (!old.read((char*)bytes.data(),bytes.size())) throw std::runtime_error("read failed");
            }
            printf("%s already complete\n",m.name.c_str()); return;
        }
    }
    old.close();
    Solver solver(m);
    solver.run();
    std::ofstream out(path,std::ios::binary);
    char placeholder[tb::HeaderSize]{};
    out.write(placeholder,sizeof placeholder);
    out.write((char*)solver.output.data(),solver.output.size());
    out.seekp(0); out.write(tb::Magic,tb::HeaderSize); out.close();
    if (!out) throw std::runtime_error("write failed: "+path);
    if (m.n < 4) lower[m.name] = std::move(solver.output);
}
}
int main(int argc,char **argv) {
    initTables();
    std::filesystem::create_directories("build/endgames");
    int limit = argc > 1 ? atoi(argv[1]) : 4;
    for (int n = 2; n <= limit && n <= 4; n++) {
        std::map<std::string,Layout> materials;
        for (int code = 0, end = int(n==2 ? 36 : n==3 ? 216 : 1296); code < end; code++) {
            int ids[4], colors = 0, k = code;
            for (int i = 0; i < n; i++, k /= 6) { ids[i] = k%6; colors |= 1 << (ids[i]/3); }
            if (colors != 3) continue;
            Layout m(ids,n);
            materials.emplace(m.name,m);
        }
        for (const auto &entry : materials) { generate(entry.second); fflush(stdout); }
    }
}
