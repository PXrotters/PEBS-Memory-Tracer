#include "perf_setup.h"
#include "ring_buffer.h"
#include "memory_map.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <poll.h>
#include <sys/wait.h>

static volatile sig_atomic_t g_child_exited = 0;
static void sigchld_handler(int) { g_child_exited = 1; }

static void usage(const char *prog)
{
    std::fprintf(stderr,
        "Usage: %s [-- ] <command> [args...]\n"
        "  Traces memory accesses of <command> using Intel PEBS.\n"
        "  Output: JSON lines on stdout (pipe to viz/live_plot.py).\n",
        prog);
    std::exit(1);
}

int main(int argc, char *argv[])
{
    if (argc < 2)
        usage(argv[0]);

    int child_start = 1;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--") == 0) {
            child_start = i + 1;
            break;
        }
    }
    if (child_start >= argc)
        usage(argv[0]);

    char **child_argv = &argv[child_start];

    // SIGCHLD handler
    struct sigaction sa{};
    sa.sa_handler = sigchld_handler;
    sa.sa_flags   = SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa, nullptr);

    // sync pipe
    int pipefd[2];
    if (pipe(pipefd) < 0) {
        std::perror("pipe");
        return 1;
    }

    // fork
    pid_t child = fork();
    if (child < 0) { std::perror("fork"); return 1; }

    // child
    if (child == 0) {
        close(pipefd[1]);
        char buf;
        (void)read(pipefd[0], &buf, 1);  // block the child until parent is ready
        close(pipefd[0]);

        execvp(child_argv[0], child_argv);
        std::perror("execvp");
        _exit(127);
    }

    // parent
    close(pipefd[0]);
    std::fprintf(stderr, "[tracer] child PID %d - setting up PEBS events …\n", child);

    // perf events (loads + stores)
    PerfEventFd loads_pfd{}, stores_pfd{};

    // setup perf events for loads and stores
    if (perf_event_setup(child, PERF_LOADS_CONFIG,  &loads_pfd)  < 0 || perf_event_setup(child, PERF_STORES_CONFIG, &stores_pfd) < 0) {
        std::fprintf(stderr, "[tracer] failed to set up perf events - aborting.\n");
        kill(child, SIGKILL);
        close(pipefd[1]);
        return 1;
    }

    // enable perf events
    perf_event_enable(&loads_pfd);
    perf_event_enable(&stores_pfd);

    std::fprintf(stderr, "[tracer] perf events enabled - releasing child …\n");

    close(pipefd[1]);

    // small delay then seed from /proc/pid/maps as fallback for any mappings that were already in place before perf was enabled.
    usleep(50000);
    MemoryMap mmap_tracker;
    mmap_tracker.seed_from_proc(child);

    
    struct pollfd pfds[2];
    pfds[0].fd     = loads_pfd.fd;
    pfds[0].events = POLLIN;
    pfds[1].fd     = stores_pfd.fd;
    pfds[1].events = POLLIN;

    long total_samples = 0;

    while (1) {
        int ret = poll(pfds, 2, 100);
        (void)ret;

        // process ring buffer for loads and stores
        total_samples += process_ring_buffer(&loads_pfd,  mmap_tracker, true);
        total_samples += process_ring_buffer(&stores_pfd, mmap_tracker, false);
        std::fflush(stdout);

        // check child exit
        if (g_child_exited) {
            int status;

            // drain remaining events
            if (waitpid(child, &status, WNOHANG) > 0) {
                int drained;
                do {
                    drained = 0;
                    drained += process_ring_buffer(&loads_pfd,  mmap_tracker, true);
                    drained += process_ring_buffer(&stores_pfd, mmap_tracker, false);
                    total_samples += drained;
                } while (drained > 0);
                std::fflush(stdout);
                break;
            }
        }
    }

    std::fprintf(stderr, "[tracer] child exited - %ld samples collected.\n", total_samples);

    perf_event_disable(&loads_pfd);
    perf_event_disable(&stores_pfd);
    perf_event_cleanup(&loads_pfd);
    perf_event_cleanup(&stores_pfd);

    return 0;
}
