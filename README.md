# PEBS Memory Tracer

A lightweight, real-time **memory access tracer** for Linux that leverages **Intel PEBS** (Processor Event-Based Sampling) to capture load/store events from a target process and visualize them with a live heatmap dashboard.

---

## Overview

The tracer attaches to a child process using the `perf_event_open` syscall, configures hardware-level **PEBS sampling** for `MEM_INST_RETIRED.ALL_LOADS` and `MEM_INST_RETIRED.ALL_STORES`, and streams sampled memory addresses as JSON lines to `stdout`. A companion Python script consumes that stream and renders a **live matplotlib dashboard** showing per-object read/write heatmaps.

### Architecture

```
┌──────────────┐      fork/exec       ┌────────────────┐
│  my_tracer   │ ──────────────────▶  │  child process  │
│  (C++ 17)    │                      │  (benchmark)    │
└──────┬───────┘                      └────────────────┘
       │  perf_event_open (PEBS)
       │  ring buffer (mmap)
       ▼
  JSON lines ──▶ stdout ──▶ pipe ──▶ viz/live_plot.py
                                          │
                                          ▼
                                   ┌──────────────┐
                                   │  matplotlib   │
                                   │  live dashboard│
                                   └──────────────┘
```

### Key Features

- **Hardware-level sampling** — uses Intel PEBS (`precise_ip = 2`) for low-overhead, high-accuracy tracing
- **Dual event tracking** — separate perf events for loads (`0x81D0`) and stores (`0x82D0`)
- **Memory map awareness** — resolves virtual addresses to object names and offsets via `/proc/<pid>/maps` and `PERF_RECORD_MMAP2` events
- **Ring buffer processing** — efficiently reads the kernel ring buffer with proper memory barriers (`lfence`)
- **Live visualization** — real-time heatmap dashboard with reads/writes split by memory object
- **Bundled benchmarks** — two synthetic workloads (sequential read, random write) for demonstration

---

## Project Structure

```
.
├── Makefile                  # Top-level build (tracer + benchmarks)
├── src/
│   ├── main.cpp              # Entry point — fork, perf setup, event loop
│   ├── perf_setup.cpp/.h     # perf_event_open wrapper, ring buffer mmap
│   ├── ring_buffer.cpp/.h    # Ring buffer consumer, MMAP2/SAMPLE parsing
│   └── memory_map.cpp/.h     # Virtual address → object+offset resolver
├── benchmarks/
│   ├── Makefile              # Benchmark build
│   ├── seq_read.c            # Sequential read over 10 MB buffer
│   └── rand_write.c          # Random write over 10 MB buffer
└── viz/
    └── live_plot.py           # Live matplotlib heatmap dashboard
```

---

## Prerequisites

| Requirement | Details |
|---|---|
| **OS** | Linux (kernel ≥ 3.16 for `PERF_RECORD_MMAP2`) |
| **CPU** | Intel with PEBS support (Nehalem or newer) |
| **Compiler** | `g++` with C++17 support |
| **Python** | Python 3.6+ with `matplotlib` |
| **Permissions** | Root, or `perf_event_paranoid ≤ 1` |

To allow non-root usage:

```bash
sudo sysctl -w kernel.perf_event_paranoid=1
```

---

## Build

```bash
# Build both the tracer and benchmarks
make

# Build only the tracer
make my_tracer

# Build only the benchmarks
make benchmarks

# Clean all build artifacts
make clean
```

---

## Usage

### Basic — trace any command

```bash
sudo ./my_tracer -- <command> [args...]
```

### With live visualization

```bash
sudo ./my_tracer -- ./benchmarks/seq_read | python3 viz/live_plot.py
```

### Examples

```bash
# Trace the sequential read benchmark with live heatmap
sudo ./my_tracer -- ./benchmarks/seq_read  | python3 viz/live_plot.py

# Trace the random write benchmark with live heatmap
sudo ./my_tracer -- ./benchmarks/rand_write | python3 viz/live_plot.py

# Save raw JSON output for later analysis
sudo ./my_tracer -- ./benchmarks/seq_read > trace_output.jsonl

# Trace an arbitrary program
sudo ./my_tracer -- ls -la
```

### JSON Output Format

Each sample is emitted as a JSON line:

```json
{
  "type": "load",
  "obj": "seq_read",
  "off": 4096,
  "obj_sz": 10485760,
  "ip_obj": "seq_read",
  "ip_off": 1234,
  "time": 123456789012345
}
```

| Field | Description |
|---|---|
| `type` | `"load"` or `"store"` |
| `obj` | Name of the memory object accessed |
| `off` | Offset within the object (bytes) |
| `obj_sz` | Total size of the memory object (bytes) |
| `ip_obj` | Object containing the instruction pointer |
| `ip_off` | Offset of the instruction within `ip_obj` |
| `time` | Kernel timestamp (nanoseconds) |

---

## How It Works

1. **Fork & sync** — the tracer forks a child process, which blocks on a pipe until perf events are configured
2. **Perf setup** — two `perf_event_open` calls create PEBS-enabled events for loads and stores, each with a 256-page ring buffer
3. **Memory map seeding** — the child's `/proc/<pid>/maps` is parsed to build an initial address → object mapping
4. **Event loop** — `poll()` watches both ring buffers; `PERF_RECORD_SAMPLE` events are decoded and printed as JSON, while `PERF_RECORD_MMAP2` events update the memory map
5. **Drain & exit** — when the child exits (`SIGCHLD`), remaining ring buffer events are drained before shutdown

---

## Visualization

The live dashboard (`viz/live_plot.py`) displays:

- **Left column** — read heatmaps per object (cyan bars)
- **Right column** — write heatmaps per object (red bars)
- **Top-N objects** — automatically ranks and displays the 6 most active memory objects
- **32 buckets** — each object's address space is divided into 32 equal-sized bins
- **Live counters** — total samples, reads, and writes updated every 250 ms

---

## Benchmarks

| Benchmark | Pattern | Description |
|---|---|---|
| `seq_read` | Sequential | Linearly reads a 10 MB buffer 50 times, producing a uniform heatmap |
| `rand_write` | Random | Xorshift PRNG-driven writes to a 10 MB buffer, producing a scattered heatmap |

Both benchmarks include `usleep(100ms)` pauses between iterations to allow the visualization to update smoothly.

---

## License

This project was developed as a university assignment. Feel free to use it for educational purposes.
