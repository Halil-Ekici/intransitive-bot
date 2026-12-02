#include "tablebase.h"
#include "tb_format.h"
#include <map>
#include <memory>
#include <cstdio>
#ifndef NO_FILES
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#endif

namespace {
struct Entry {
    tb::Layout layout;
    const uint8_t *bytes = nullptr;
};
Entry entries[2401]; // sorted piece IDs in base 7, with digits 1..6

// Read-only mappings share the same physical pages between match engines.
// They live until process exit and are installed before any search thread runs.
const uint8_t *mapTable(const tb::Layout &layout) {
#ifndef NO_FILES
    const size_t size = tb::HeaderSize + layout.size();
    std::string path = layout.file();
    const uint8_t *ptr = nullptr;
#ifdef _WIN32
    HANDLE file = CreateFileA(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                              OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file == INVALID_HANDLE_VALUE) return nullptr;
    LARGE_INTEGER actual;
    HANDLE mapping = nullptr;
    if (GetFileSizeEx(file,&actual) && actual.QuadPart == (long long)size)
        mapping = CreateFileMappingA(file,nullptr,PAGE_READONLY,0,0,nullptr);
    CloseHandle(file);
    if (mapping) {
        ptr = (const uint8_t*)MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);
        CloseHandle(mapping);
    }
    if (ptr && memcmp(ptr,tb::Magic,tb::HeaderSize)) {
        UnmapViewOfFile(ptr); ptr = nullptr;
    }
#else
    int fd = open(path.c_str(),O_RDONLY);
    if (fd < 0) return nullptr;
    struct stat st;
    if (!fstat(fd,&st) && size_t(st.st_size) == size) {
        void *address = mmap(nullptr,size,PROT_READ,MAP_SHARED,fd,0);
        if (address != MAP_FAILED) ptr = (const uint8_t*)address;
    }
    close(fd);
    if (ptr && memcmp(ptr,tb::Magic,tb::HeaderSize)) {
        munmap((void*)ptr,size); ptr = nullptr;
    }
#endif
    if (ptr) return ptr+tb::HeaderSize;
#endif
    return nullptr;
}
}

void tbInit() {
    std::map<std::string,const uint8_t*> mapped;
    for (int key = 1; key < 2401; key++) {
        int ids[4], n = 0, colors = 0;
        for (int k = key; k; k /= 7) { ids[n++] = k % 7 - 1; }
        std::reverse(ids,ids+n);
        if (ids[0] < 0 || !std::is_sorted(ids,ids+n)) continue;
        for (int i = 0; i < n; i++) colors |= 1 << (ids[i]/3);
        if (colors != 3) continue;
        auto &entry = entries[key];
        entry.layout = tb::Layout(ids,n);
        auto [it, fresh] = mapped.emplace(entry.layout.name,nullptr);
        if (fresh) it->second = mapTable(entry.layout);
        entry.bytes = it->second;
    }
}

int tbDistance(const Position &p) {
    int us = p.stm, them = us ^ 1;
    if ((p.occ[them] & bit(enemyBase(them))) || !p.occ[us]) return 0;
    if (!p.occ[them] || (p.occ[us] & bit(enemyBase(us)))) return -1; // unreachable with this turn
    if (popcnt(p.occ[0] | p.occ[1]) > 4) return -1;
    if (p.rule >= 200) return p.hasLegalMove() ? TB_DRAW : 0;
    int squares[4], n = 0, key = 0;
    for (int id = 0; id < 6; id++) {
        BB pieces = p.pc[id/3][id%3];
        while (pieces) {
            squares[n++] = poplsb(pieces);
            key = key*7+id+1;
        }
    }
    const auto &entry = entries[key];
    if (!entry.bytes) return -1;
    int d = entry.bytes[entry.layout.index(squares,us)];
    return d == TB_DRAW || d <= 200 - p.rule ? d : -1;
}
