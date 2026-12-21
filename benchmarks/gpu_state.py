# The GPU performance states a Metal System Trace recorded, and how long
# each lasted; with --expect STATE, exits 1 unless that state held for 99% of
# the trace (a pinned benchmark's check: the state takes a moment to apply).
#
#   python3 benchmarks/gpu_state.py TRACE [--expect Maximum]

import subprocess
import sys
import xml.etree.ElementTree as ET
from collections import Counter

XPATH = '/trace-toc/run[@number="1"]/data/table[@schema="gpu-performance-state-intervals"]'


def states(trace: str) -> Counter:
    out = subprocess.run(["xcrun", "xctrace", "export", "--input", trace, "--xpath", XPATH],
                         capture_output=True, text=True, check=True).stdout
    node = ET.fromstring(out).find("node")
    total = Counter()
    if node is None or node.find("schema") is None:
        return total
    cols = [c.find("mnemonic").text for c in node.find("schema").findall("col")]
    ids = {}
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
        total[vals["gpu-performance-state"].attrib.get("fmt", "?")] += int(vals["duration"].text)
    return total


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit("usage: gpu_state.py TRACE [--expect STATE]")
    expect = args[args.index("--expect") + 1] if "--expect" in args else None
    total = states(args[0])
    all_ns = sum(total.values())
    if all_ns == 0:
        print("gpu state: none recorded")
        sys.exit(1 if expect else 0)
    print("gpu state: " + ", ".join(f"{s} {100.0 * ns / all_ns:.1f}%" for s, ns in total.most_common()))
    if expect and total[expect] < 0.99 * all_ns:
        print(f"gpu state: not pinned at {expect}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
