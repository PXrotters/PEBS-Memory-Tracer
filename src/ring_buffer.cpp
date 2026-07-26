#include "ring_buffer.h"

#include <linux/perf_event.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

// Read barrier to ensure we see the data the kernel wrote before we read data_head
#define rmb()  __asm__ volatile("lfence" ::: "memory")

// PERF_RECORD_MMAP2 layout
struct mmap2_event {
    struct perf_event_header header;
    uint32_t pid;
    uint32_t tid;
    uint64_t addr;
    uint64_t len;
    uint64_t pgoff;
    uint32_t maj;
    uint32_t min;
    uint64_t ino;
    uint64_t ino_generation;
    uint32_t prot;
    uint32_t flags;
    char filename[1];
};

// function that updates the trace's memory map with the new mmap2 event
static void handle_mmap2(const void *data, MemoryMap &mm)
{
    auto *ev = reinterpret_cast<const mmap2_event *>(data);
    mm.add(ev->addr, ev->len, ev->pgoff, ev->filename);
}

// function that outputs the sample to stdout in JSON format
static void handle_sample(const void *data, bool is_load, const MemoryMap &mm) {
    const uint8_t *p = reinterpret_cast<const uint8_t *>(data) + sizeof(struct perf_event_header);
    uint64_t ip, time, addr;
    uint32_t pid, tid;

    std::memcpy(&ip, p, 8); p += 8;
    std::memcpy(&pid, p, 4); p += 4;
    std::memcpy(&tid, p, 4); p += 4;
    std::memcpy(&time, p, 8); p += 8;
    std::memcpy(&addr, p, 8); p += 8;

    LookupResult data_loc = mm.lookup(addr);
    LookupResult code_loc = mm.lookup(ip);

    std::printf(
        "{\"type\":\"%s\","
         "\"obj\":\"%s\",\"off\":%lu,\"obj_sz\":%lu,"
         "\"ip_obj\":\"%s\",\"ip_off\":%lu,"
         "\"time\":%lu}\n",
        is_load ? "load" : "store",
        data_loc.name.c_str(),
        (unsigned long)data_loc.offset,
        (unsigned long)data_loc.obj_size,
        code_loc.name.c_str(),
        (unsigned long)code_loc.offset,
        (unsigned long)time);
}

int process_ring_buffer(PerfEventFd *pfd, MemoryMap &mmap_tracker, bool is_load) {
    auto *meta = reinterpret_cast<struct perf_event_mmap_page *>(pfd->mmap_base);
    uint64_t head = meta->data_head;
    rmb();
    uint64_t tail = meta->data_tail;

    if (head == tail)
        return 0;

    char *data_base = reinterpret_cast<char *>(pfd->mmap_base) + meta->data_offset;
    const size_t data_size = pfd->data_size;

    int count = 0;

    // temporary buffer for events that wrap around the ring boundary
    alignas(8) char tmp[8192];

    // process each event in the ring buffer
    while (tail < head) {
        uint64_t off = tail % data_size;
        auto *hdr = reinterpret_cast<struct perf_event_header *>(data_base + off);
        const void *event_data;

        if (off + hdr->size > data_size) {
            size_t first  = data_size - off;
            size_t second = hdr->size - first;
            std::memcpy(tmp, data_base + off, first);
            std::memcpy(tmp + first, data_base, second);
            event_data = tmp;
            hdr = reinterpret_cast<struct perf_event_header *>(tmp);
        } else {
            event_data = data_base + off;
        }

        switch (hdr->type) {
        case PERF_RECORD_MMAP2:
            handle_mmap2(event_data, mmap_tracker);
            break;
        case PERF_RECORD_SAMPLE:
            handle_sample(event_data, is_load, mmap_tracker);
            ++count;
            break;
        case PERF_RECORD_MMAP:
        case PERF_RECORD_COMM:
        case PERF_RECORD_EXIT:
        case PERF_RECORD_FORK:
        case PERF_RECORD_LOST:
            break;
        default:
            break;
        }

        tail += hdr->size;
    }

    // tell the kernel we consumed everything
    meta->data_tail = tail;
    __sync_synchronize();

    return count;
}
