#pragma once

#include <linux/perf_event.h>
#include <stdint.h>
#include <sys/types.h>

// Raw event configs for Intel MEM_INST_RETIRED
#define PERF_LOADS_CONFIG   0x81D0u
#define PERF_STORES_CONFIG  0x82D0u

// Number of data pages in the ring buffer
#define RING_BUFFER_PAGES   256

struct PerfEventFd {
    int fd;
    void *mmap_base;
    size_t mmap_size;
    size_t data_size;
};

int  perf_event_setup  (pid_t pid, uint64_t raw_config, PerfEventFd *out);
int  perf_event_enable (const PerfEventFd *pfd);
int  perf_event_disable(const PerfEventFd *pfd);
void perf_event_cleanup(PerfEventFd *pfd);
