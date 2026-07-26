#!/usr/bin/env python3

import sys
import os
import json
import select
import fcntl
from collections import defaultdict

import matplotlib
matplotlib.use("TkAgg")
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation

NUM_BUCKETS = 32
MAX_OBJECTS = 6
UPDATE_MS = 250

class TraceData:
    def __init__(self):
        self.reads  = defaultdict(lambda: [0] * NUM_BUCKETS)
        self.writes = defaultdict(lambda: [0] * NUM_BUCKETS)
        self.obj_sizes = {}
        self.total_reads  = 0
        self.total_writes = 0
        self.total_samples = 0

    # adds a sample to the trace data
    def add(self, sample: dict):
        obj = sample.get("obj", "[unknown]")
        off = sample.get("off", 0)
        obj_sz = sample.get("obj_sz", 0)
        stype = sample.get("type", "load")

        prev = self.obj_sizes.get(obj, 0)
        if obj_sz > prev:
            self.obj_sizes[obj] = obj_sz

        sz = self.obj_sizes.get(obj, 1) or 1
        bucket = min(int(off * NUM_BUCKETS / sz), NUM_BUCKETS - 1)
        bucket = max(bucket, 0)

        if stype == "load":
            self.reads[obj][bucket] += 1
            self.total_reads += 1
        else:
            self.writes[obj][bucket] += 1
            self.total_writes += 1
        self.total_samples += 1

    # returns the top objects by total accesses
    def top_objects(self, n=MAX_OBJECTS):
        all_objs = set(self.reads) | set(self.writes)
        ranked = sorted(all_objs, key=lambda o: sum(self.reads[o]) + sum(self.writes[o]), reverse=True)
        return ranked[:n]

def make_stdin_nonblocking():
    fd = sys.stdin.fileno()
    fl = fcntl.fcntl(fd, fcntl.F_GETFL)
    fcntl.fcntl(fd, fcntl.F_SETFL, fl | os.O_NONBLOCK)

# reads all currently available JSON lines
def drain_stdin(data: TraceData):
    count = 0
    while True:
        rdy, _, _ = select.select([sys.stdin], [], [], 0)
        if not rdy:
            break
        try:
            line = sys.stdin.readline()
            if not line:
                return count, True
            line = line.strip()
            if not line:
                continue
            sample = json.loads(line)
            data.add(sample)
            count += 1
        except (IOError, json.JSONDecodeError):
            break
    return count, False

COL_BG       = "#0f0f1a"
COL_PANEL    = "#16213e"
COL_READS    = "#00d2ff"
COL_WRITES   = "#ff6b6b"
COL_TEXT     = "#cccccc"
COL_GRID     = "#222244"

def main():
    make_stdin_nonblocking()
    data = TraceData()
    eof = False

    fig = plt.figure(figsize=(15, 9))
    fig.patch.set_facecolor(COL_BG)
    fig.suptitle("PEBS Memory Tracer — Live View", fontsize=15, fontweight="bold", color="white", y=0.99)

    def update(_frame):
        nonlocal eof

        if not eof:
            _, got_eof = drain_stdin(data)
            if got_eof:
                eof = True

        top = data.top_objects()
        if not top:
            return

        n = len(top)
        fig.clear()
        fig.patch.set_facecolor(COL_BG)
        fig.suptitle(
            f"PEBS Memory Tracer  ·  "
            f"Samples: {data.total_samples:,}   "
            f"Reads: {data.total_reads:,}   "
            f"Writes: {data.total_writes:,}"
            + ("   [stream ended]" if eof else ""),
            fontsize=13, fontweight="bold", color="white", y=0.99,
        )

        gs = fig.add_gridspec(n, 2, hspace=0.55, wspace=0.25, left=0.07, right=0.97, top=0.93, bottom=0.04)

        xs = range(NUM_BUCKETS)

        for i, obj in enumerate(top):
            # reads column
            ax_r = fig.add_subplot(gs[i, 0])
            ax_r.set_facecolor(COL_PANEL)
            ax_r.bar(xs, data.reads[obj], color=COL_READS, alpha=0.85, width=1.0, edgecolor="none")
            total_r = sum(data.reads[obj])
            ax_r.text(0.01, 0.92, f"{obj}  ({total_r:,})",
                      transform=ax_r.transAxes, fontsize=7, color="white", va="top",
                      bbox=dict(boxstyle="round,pad=0.3", facecolor="#0a0a23", alpha=0.85))
            if i == 0:
                ax_r.set_title("READS", fontsize=10, color=COL_READS, fontweight="bold")
            ax_r.tick_params(colors="#666", labelsize=5)
            ax_r.set_xlim(-0.5, NUM_BUCKETS - 0.5)
            ax_r.grid(axis="y", color=COL_GRID, linewidth=0.3)
            for sp in ax_r.spines.values():
                sp.set_color("#333")

            # writes column
            ax_w = fig.add_subplot(gs[i, 1])
            ax_w.set_facecolor(COL_PANEL)
            ax_w.bar(xs, data.writes[obj], color=COL_WRITES, alpha=0.85, width=1.0, edgecolor="none")
            total_w = sum(data.writes[obj])
            ax_w.text(0.01, 0.92, f"{obj}  ({total_w:,})", transform=ax_w.transAxes, fontsize=7, color="white",
                      va="top", bbox=dict(boxstyle="round,pad=0.3", facecolor="#0a0a23", alpha=0.85))
            if i == 0:
                ax_w.set_title("WRITES", fontsize=10, color=COL_WRITES, fontweight="bold")
            ax_w.tick_params(colors="#666", labelsize=5)
            ax_w.set_xlim(-0.5, NUM_BUCKETS - 0.5)
            ax_w.grid(axis="y", color=COL_GRID, linewidth=0.3)
            for sp in ax_w.spines.values():
                sp.set_color("#333")

    anim = FuncAnimation(fig, update, interval=UPDATE_MS, cache_frame_data=False)
    plt.show()


if __name__ == "__main__":
    main()
