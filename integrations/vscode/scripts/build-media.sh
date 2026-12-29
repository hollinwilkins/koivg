#!/bin/sh
# kuiapp's wasm build into media/ (cmake's koivg-preview-media, in the wasm
# preset's build-wasm), or, with package, the .vsix too (koivg-preview-vsix)
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
root="$here/../.."
[ -d "$root/build-wasm" ] || cmake --preset wasm -S "$root"
target=koivg-preview-media
[ "$1" = package ] && target=koivg-preview-vsix
cmake --build "$root/build-wasm" --target "$target"
