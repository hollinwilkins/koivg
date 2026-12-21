#!/bin/sh
# Runs koivg's benchmarks with the glfw3 harness (headless, 1024x1024 rgba8)
# and prints each one's median encode, submit + GPU and frame times, then
# its GPU time by kernel and render pass.
#
#   benchmarks/run.sh BUILD_DIR [BENCHMARK...]
#
# BUILD_DIR is a CMake build of koivg (the harness at
# BUILD_DIR/examples/glfw3-harness/glfw3-harness). The benchmarks, all by
# default:
#   tiger            the Ghostscript tiger
#   tigers           sixteen tigers, turning
#   paris30k         Paris 30k (about 30k paths, many abutting)
#   fast-path        a UI of rects, rect clips and blurs (fast path), against
#                    the same scene by coarse rendering (--coarse) and with
#                    its rects and clips as paths (fast-path-paths)
#
# Run it from anywhere; the assets are the repository's (tests/assets/svg).
# KOI_BACKEND picks the GPU backend (metal, vulkan or webgpu). FRAMES (default
# 200) and PROFILE_FRAMES (default 20) set the frames timed and profiled.
set -eu

if [ $# -lt 1 ]; then
    sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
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
[ $# -gt 0 ] || set -- tiger tigers paris30k fast-path

cd "$root"
bench() {
    echo "== $1"
    shift
    "$harness" --bench "$frames" --profile "$profile" --format rgba8 "$@"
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
        *) echo "run.sh: no benchmark $b" >&2; exit 2 ;;
    esac
done
