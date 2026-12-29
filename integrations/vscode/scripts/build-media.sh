#!/bin/sh
# kuiapp's wasm build (the wasm preset's build-wasm) into media/: the
# webview's preview.
set -e
here="$(cd "$(dirname "$0")/.." && pwd)"
root="$here/../.."
cmake --build "$root/build-wasm" --target kuiapp
for f in kuiapp.js kuiapp.wasm kuiapp.data; do cp "$root/build-wasm/examples/kuiapp/$f" "$here/media/$f"; done
echo "media: $(ls "$here/media")"
