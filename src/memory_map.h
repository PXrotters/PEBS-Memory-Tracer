#pragma once

#include <string>
#include <vector>
#include <cstdint>

struct MemRegion {
    uint64_t    start;
    uint64_t    end;
    uint64_t    pgoff;
    std::string filename;
};

struct LookupResult {
    std::string name;
    uint64_t    offset;
    uint64_t    obj_size;
    bool        found;
};

class MemoryMap {
public:
    // add a memory region
    void add(uint64_t addr, uint64_t len, uint64_t pgoff, const char *fname);

    // look up which object contains `addr`
    LookupResult lookup(uint64_t addr) const;

    // seed map from /proc/<pid>/maps
    void seed_from_proc(pid_t pid);

    void clear();
    const std::vector<MemRegion>& regions() const { return regions_; }

private:
    std::vector<MemRegion> regions_;
};
