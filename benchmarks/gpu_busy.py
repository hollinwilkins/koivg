"""A process's GPU busy time a frame, from a Metal System Trace.

    python3 -I benchmarks/gpu_busy.py TRACE [PROCESS]
    python3 -I benchmarks/gpu_busy.py TRACE --map MAP

Each command buffer's time on the GPU: its top-level work's intervals
(compute, vertex, fragment, blits) merged, so overlapping work counts once.
koivg submits one command buffer a frame, so the median of them is the
frame's GPU time. Recorded with the GPU pinned (run.sh's PIN, the gate),
it doesn't depend on the clock the GPU picks, nor on when the CPU submits.
PROCESS is the traced program's name (default glfw3-harness).

With --map, one trace of several runs (each its own process, as the gate
traces a round): MAP's lines are a process id and a name, and each name's
line is its process's time ("NAME gpu busy ..."), in MAP's order.
"""

import re
import statistics
import subprocess
import sys
import xml.etree.ElementTree as ET
from collections import defaultdict

XPATH = '/trace-toc/run[@number="1"]/data/table[@schema="metal-gpu-intervals"]'


def busy(trace: str, process: str) -> dict:
    """Each process id's command buffers' busy times (ns), for processes
    named process."""
    out = subprocess.run(["xcrun", "xctrace", "export", "--input", trace, "--xpath", XPATH],
                         capture_output=True, text=True, check=True).stdout
    node = ET.fromstring(out).find("node")
    if node is None or node.find("schema") is None:
        return {}
    cols = [c.find("mnemonic").text for c in node.find("schema").findall("col")]
    ids = {}
    # (process id, command buffer) -> its intervals
    buffers = defaultdict(list)
    for row in node.findall("row"):
        vals = {}
        for col, el in zip(cols, list(row)):
            # repeated values are references to an element given earlier
            if "ref" in el.attrib:
                el = ids[el.attrib["ref"]]
            else:
                for sub in el.iter():
                    if "id" in sub.attrib:
                        ids[sub.attrib["id"]] = sub
            vals[col] = el
        fmt = vals["process"].attrib.get("fmt", "")
        if process not in fmt or vals["event-depth"].text != "0":
            continue
        pid = re.search(r"\((\d+)\)\s*$", fmt)
        start = int(vals["start"].text)
        key = (pid.group(1) if pid else "", vals["cmdbuffer-id"].text)
        buffers[key].append((start, start + int(vals["duration"].text)))
    times = defaultdict(list)
    for (pid, _), intervals in buffers.items():
        intervals.sort()
        total, start, end = 0, None, None
        for a, b in intervals:
            if end is None or a > end:
                if end is not None:
                    total += end - start
                start, end = a, b
            else:
                end = max(end, b)
        total += end - start
        times[pid].append(total)
    return times


def line(times: list) -> str:
    if not times:
        return "gpu busy: none recorded"
    return f"gpu busy {statistics.median(times) / 1e6:.4f} ms a frame (median of {len(times)} command buffers)"


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: gpu_busy.py TRACE [PROCESS] | TRACE --map MAP")
    if len(sys.argv) == 4 and sys.argv[2] == "--map":
        times = busy(sys.argv[1], "glfw3-harness")
        for entry in open(sys.argv[3]):
            pid, _, name = entry.strip().partition(" ")
            if name:
                print(f"{name} {line(times.get(pid, []))}")
        return
    by_pid = busy(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "glfw3-harness")
    times = [t for ts in by_pid.values() for t in ts]
    print(line(times))
    if not times:
        sys.exit(1)


if __name__ == "__main__":
    main()
