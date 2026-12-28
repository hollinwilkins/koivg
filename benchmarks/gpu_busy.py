"""A process's GPU busy time a frame, from a Metal System Trace.

    python3 -I benchmarks/gpu_busy.py TRACE [PROCESS]

Each command buffer's time on the GPU: its top-level work's intervals
(compute, vertex, fragment, blits) merged, so overlapping work counts once.
koivg submits one command buffer a frame, so the median of them is the
frame's GPU time. Recorded with the GPU pinned (run.sh's PIN, the gate),
it doesn't depend on the clock the GPU picks, nor on when the CPU submits.
PROCESS is the traced program's name (default glfw3-harness).
"""

import statistics
import subprocess
import sys
import xml.etree.ElementTree as ET
from collections import defaultdict

XPATH = '/trace-toc/run[@number="1"]/data/table[@schema="metal-gpu-intervals"]'


def busy(trace: str, process: str) -> list:
    out = subprocess.run(["xcrun", "xctrace", "export", "--input", trace, "--xpath", XPATH],
                         capture_output=True, text=True, check=True).stdout
    node = ET.fromstring(out).find("node")
    if node is None or node.find("schema") is None:
        return []
    cols = [c.find("mnemonic").text for c in node.find("schema").findall("col")]
    ids = {}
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
        if process not in vals["process"].attrib.get("fmt", "") or vals["event-depth"].text != "0":
            continue
        start = int(vals["start"].text)
        buffers[vals["cmdbuffer-id"].text].append((start, start + int(vals["duration"].text)))
    times = []
    for intervals in buffers.values():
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
        times.append(total)
    return times


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: gpu_busy.py TRACE [PROCESS]")
    times = busy(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "glfw3-harness")
    if not times:
        print("gpu busy: none recorded")
        sys.exit(1)
    print(f"gpu busy {statistics.median(times) / 1e6:.4f} ms a frame (median of {len(times)} command buffers)")


if __name__ == "__main__":
    main()
