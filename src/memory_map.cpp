#include "memory_map.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

// function to get the basename of a path
static std::string basename_of(const std::string &path)
{
    if (path.empty() || path[0] == '[')
        return path;
    auto pos = path.rfind('/');
    return (pos != std::string::npos) ? path.substr(pos + 1) : path;
}

// function to add a memory region
void MemoryMap::add(uint64_t addr, uint64_t len, uint64_t pgoff, const char *fname)
{
    // if the filename is empty or starts with '[', it's an anonymous region
    std::string name = (fname && fname[0]) ? fname : "[anon]";

    // update if the exact same region already exists
    for (auto &r : regions_) {
        if (r.start == addr && r.end == addr + len) {
            r.pgoff = pgoff;
            r.filename = name;
            return;
        }
    }

    regions_.push_back({addr, addr + len, pgoff, std::move(name)});

    // keep sorted by start address for binary search
    std::sort(regions_.begin(), regions_.end(), [](const MemRegion &a, const MemRegion &b) {return a.start < b.start;});
}

// function to find the memory region for a given address
LookupResult MemoryMap::lookup(uint64_t addr) const
{
    LookupResult res;
    res.found = false;
    res.offset = 0;
    res.obj_size = 0;
    res.name = "[unknown]";

    // binary search for the address
    int lo = 0, hi = static_cast<int>(regions_.size()) - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (addr < regions_[mid].start)
            hi = mid - 1;
        else if (addr >= regions_[mid].end)
            lo = mid + 1;
        else {
            const MemRegion &r = regions_[mid];
            res.found    = true;
            res.name     = basename_of(r.filename);
            bool is_anon = r.filename.empty()
                        || r.filename[0] == '['
                        || r.filename.find("anon") != std::string::npos
                        || r.filename.find('/') == std::string::npos;
            uint64_t raw_off = (addr - r.start) + (is_anon ? 0 : r.pgoff);
            res.offset   = raw_off;
            res.obj_size = r.end - r.start;
            return res;
        }
    }
    return res;
}

// function to sync the memory map with the child process's memory map
void MemoryMap::seed_from_proc(pid_t pid)
{
    char path[64];
    std::snprintf(path, sizeof(path), "/proc/%d/maps", pid);

    std::ifstream ifs(path);
    if (!ifs.is_open())
        return;

    std::string line;
    // read each line from the maps file
    while (std::getline(ifs, line)) {
        uint64_t start, end, offset;
        char dash, perms[8];
        unsigned int dev_maj, dev_min;
        unsigned long inode;

        int n = std::sscanf(line.c_str(), "%lx%c%lx %4s %lx %x:%x %lu", &start, &dash, &end, perms, &offset, &dev_maj, &dev_min, &inode);
        if (n < 8) continue;

        const char *p = line.c_str();
        int fields = 0;
        while (*p && fields < 5) {
            while (*p && *p != ' ' && *p != '\t') ++p;
            while (*p == ' ' || *p == '\t') ++p;
            ++fields;
        }
        std::string fname = p;
        auto it = fname.begin();
        while (it != fname.end() && (*it == ' ' || *it == '\t')) ++it;
        fname.erase(fname.begin(), it);
        while (!fname.empty() && (fname.back() == ' ' || fname.back() == '\n' || fname.back() == '\r'))
            fname.pop_back();

        if (fname.empty()) fname = "[anon]";

        add(start, end - start, offset, fname.c_str());
    }
}

void MemoryMap::clear() { regions_.clear(); }
