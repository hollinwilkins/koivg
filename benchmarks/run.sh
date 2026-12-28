#!/bin/sh
# Runs koivg's benchmarks with the glfw3 harness (headless, 1024x1024 rgba8;
# fast-path-large 2048x2048)
# and prints each one's median encode and submit times and its frame time,
# its frames' periods (median and tail), the instructions it takes (macOS),
# then its GPU time by kernel and render pass.
#
#   benchmarks/run.sh BUILD_DIR [BENCHMARK...]
#
# BUILD_DIR is a CMake build of koivg (the harness at
# BUILD_DIR/examples/glfw3-harness/glfw3-harness). The benchmarks, all by
# default:
#   tiger            the Ghostscript tiger
#   tigers           sixteen tigers, turning (one kvg_scene appended 16 times)
#   paris30k         Paris 30k (about 30k paths, many abutting)
#   fast-path        a UI of rects, rect clips and blurs (fast path), against
#                    the same scene by coarse rendering (--coarse) and with
#                    its rects and clips as paths (fast-path-paths)
#   fast-path-large  fast-path's UI at 2048x2048: 120 panels, with text
#
# Environment:
#   KOI_BACKEND      the GPU backend (metal, vulkan or webgpu)
#   FRAMES           frames timed (default 200); PROFILE_FRAMES profiled (20)
#   SYNC=1           wait for each frame before the next (--sync): frame
#                    latency, not throughput. Pin the GPU's state with it.
#   HOT=1            the benchmarking thread at the highest priority,
#                    polling for frames (--hot): less noise from the CPU's
#                    clock and wake-ups
#   PIN=STATE        macOS: record each run with Instruments (xctrace), the
#                    GPU held at STATE (Minimum, Medium or Maximum) by the
#                    template benchmarks/gpu-<state>.tracetemplate, and fail
#                    unless the trace shows STATE for 99% of the run, then
#                    print its GPU busy time a frame (gpu_busy.py: the same
#                    work at the same clock, whenever it was submitted).
#                    The traces are kept in BUILD_DIR/benchmark-traces.
#
# Apple GPUs pick their clock from the work they see: frames waited for one
# at a time leave the GPU idle between them, and it stays at a low clock.
# Unpinned, SYNC=1 measures that policy as much as the renderer.
set -eu

if [ $# -lt 1 ]; then
    sed -n '2,39p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
fi
build=$1
shift
root=$(cd "$(dirname "$0")/.." && pwd)
case $build in /*) ;; *) build=$(pwd)/$build ;; esac
harness=$build/examples/glfw3-harness/glfw3-harness
if [ ! -x "$harness" ]; then
    echo "run.sh: no harness at $harness (build the glfw3-harness target)" >&2
    exit 1
fi
frames=${FRAMES:-200}
profile=${PROFILE_FRAMES:-20}
sync=
[ "${SYNC:-0}" = 1 ] && sync=--sync
hot=
[ "${HOT:-0}" = 1 ] && hot=--hot
pin=${PIN:-}
template=
if [ -n "$pin" ]; then
    lower=$(printf %s "$pin" | tr '[:upper:]' '[:lower:]')
    template=$root/benchmarks/gpu-$lower.tracetemplate
    if [ ! -f "$template" ]; then
        echo "run.sh: no template $template (see benchmarks/README.md: pinning the GPU)" >&2
        exit 1
    fi
    traces=$build/benchmark-traces
    mkdir -p "$traces"
fi
[ $# -gt 0 ] || set -- tiger tigers paris30k fast-path fast-path-large

cd "$root"
bench() {
    name=$1
    shift
    echo "== $name${sync:+ (synchronized)}${pin:+ (GPU pinned at $pin)}"
    if [ -z "$pin" ]; then
        "$harness" --bench "$frames" --profile "$profile" --format rgba8 $sync $hot "$@"
    else
        trace=$traces/$(printf %s "$name" | tr -c 'A-Za-z0-9-' '_').trace
        rm -rf "$trace"
        xcrun xctrace record --quiet --no-prompt --template "$template" --output "$trace" \
            --target-stdout - ${KOI_BACKEND:+--env} ${KOI_BACKEND:+"KOI_BACKEND=$KOI_BACKEND"} \
            --launch -- "$harness" --bench "$frames" --profile "$profile" --format rgba8 $sync $hot "$@"
        python3 -I "$root/benchmarks/gpu_state.py" "$trace" --expect "$pin"
        python3 -I "$root/benchmarks/gpu_busy.py" "$trace"
    fi
    echo
}
for b in "$@"; do
    case $b in
        tiger) bench "tiger" tiger ;;
        tigers) bench "tigers" tigers ;;
        paris30k) bench "paris30k" paris ;;
        fast-path)
            bench "fast-path (fast path)" fast-path
            bench "fast-path (coarse rendering)" --coarse fast-path
            bench "fast-path (as paths)" fast-path-paths
            ;;
        fast-path-large) bench "fast-path-large (2048x2048)" --size 2048 fast-path-large ;;
        *) echo "run.sh: no benchmark $b" >&2; exit 2 ;;
    esac
done
