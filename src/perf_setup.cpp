#include "perf_setup.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>

// syscall wrapper
static long sys_perf_event_open(struct perf_event_attr *attr, pid_t pid, int cpu, int group_fd, unsigned long flags)
{
    return syscall(__NR_perf_event_open, attr, pid, cpu, group_fd, flags);
}

// function to set up perf events
int perf_event_setup(pid_t pid, uint64_t raw_config, PerfEventFd *out)
{
    struct perf_event_attr pe;
    std::memset(&pe, 0, sizeof(pe));

    pe.type = PERF_TYPE_RAW;
    pe.size = sizeof(pe);
    pe.config = raw_config;
    pe.sample_period = 1000;  // sample every 1000 events
    pe.sample_type = PERF_SAMPLE_IP | PERF_SAMPLE_TID | PERF_SAMPLE_TIME | PERF_SAMPLE_ADDR;

    pe.precise_ip = 2; // PEBS
    pe.disabled = 1;
    pe.exclude_kernel = 1;
    pe.exclude_hv = 1;

    // Ask the kernel to push mmap records into the ring buffer so we can track which files/regions are mapped where.
    pe.mmap = 1;
    pe.mmap_data = 1;
    pe.mmap2 = 1;
    pe.comm = 1;
    pe.task = 1;
    pe.sample_id_all = 1;
    pe.wakeup_events = 1;

    int fd = (int)sys_perf_event_open(&pe, pid, -1, -1, PERF_FLAG_FD_CLOEXEC);
    if (fd < 0) {
        std::fprintf(stderr, "[perf] perf_event_open(config=0x%lx, pid=%d) failed: %s\n", (unsigned long)raw_config, pid, std::strerror(errno));
        if (errno == EACCES)
            std::fprintf(stderr,
                "[perf] hint: run as root or set "
                "/proc/sys/kernel/perf_event_paranoid to 1 or lower\n");
        return -1;
    }

    // mmap the ring buffer
    const size_t page_size = (size_t)sysconf(_SC_PAGESIZE);
    const size_t mmap_size = (1 + RING_BUFFER_PAGES) * page_size;

    // map the ring buffer into the tracer's address space
    void *base = ::mmap(nullptr, mmap_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (base == MAP_FAILED) {
        std::fprintf(stderr, "[perf] mmap ring buffer failed: %s\n", std::strerror(errno));
        ::close(fd);
        return -1;
    }

    out->fd = fd;
    out->mmap_base = base;
    out->mmap_size = mmap_size;
    out->data_size = RING_BUFFER_PAGES * page_size;
    return 0;
}

int perf_event_enable(const PerfEventFd *pfd)
{
    return ::ioctl(pfd->fd, PERF_EVENT_IOC_ENABLE, 0);
}

int perf_event_disable(const PerfEventFd *pfd)
{
    return ::ioctl(pfd->fd, PERF_EVENT_IOC_DISABLE, 0);
}

void perf_event_cleanup(PerfEventFd *pfd)
{
    if (pfd->mmap_base && pfd->mmap_base != MAP_FAILED) {
        ::munmap(pfd->mmap_base, pfd->mmap_size);
        pfd->mmap_base = nullptr;
    }
    if (pfd->fd >= 0) {
        ::close(pfd->fd);
        pfd->fd = -1;
    }
}
