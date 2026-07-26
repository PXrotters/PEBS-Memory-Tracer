#pragma once

#include "perf_setup.h"
#include "memory_map.h"

int process_ring_buffer(PerfEventFd *pfd, MemoryMap &mmap_tracker, bool is_load);
