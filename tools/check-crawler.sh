#!/bin/bash
# examples/apps/crawler.jsx drawn by kuiapp (a window opens for each shot) at
# 320x200, 640x400 and 960x600, and its bottom bar checked against UI.png's
# art, pixel for pixel (tools/crawler/check.py).
#   tools/check-crawler.sh [kuiapp]   (default: build-debug's)
set -e
cd "$(dirname "$0")/.."
kuiapp=${1:-build-debug/examples/kuiapp/kuiapp}
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
shots=()
for size in 320x200 640x400 960x600; do
  "$kuiapp" examples/apps/crawler.jsx --size "$size" --shot "$out/crawler-$size.png" > /dev/null
  shots+=("$out/crawler-$size.png")
done
python3 -I tools/crawler/check.py tests/assets/texture-ui/UI.png "${shots[@]}"
