#!/bin/sh
# kuijs's tests on the web's wasm, in node: its ffi module through JS, then
# with typed adapters alone. emcc: the wasm preset's (build-wasm/.emsdk),
# else $EMCC, else the PATH's.
#     tools/kuijs/test_wasm.sh [out dir]
set -e
cd "$(dirname "$0")/../.."
out="${1:-build-wasm-tests}"
mkdir -p "$out"
emcc="${EMCC:-emcc}"
[ -z "$EMCC" ] && [ -x build-wasm/.emsdk/upstream/emscripten/emcc ] && emcc=build-wasm/.emsdk/upstream/emscripten/emcc
q=dependencies/quickjs-ng
u=dependencies/hw/dependencies/unity
for variant in js adapters; do
    defs=""
    [ "$variant" = adapters ] && defs=-DKUIJS_FFI_ADAPTERS_ONLY
    "$emcc" -O2 $defs -DKOI_NO_WEBGPU -DUNITY_SUPPORT_64 -D_GNU_SOURCE -std=gnu99 \
        -I"$u" -I. -Idependencies/hw -isystem dependencies/b_stacktrace \
        -isystem dependencies/hw/dependencies/kb -isystem dependencies/koicc -isystem "$q" \
        tests/kuijs_tests.c "$u/unity.c" "$q/quickjs.c" "$q/dtoa.c" "$q/libregexp.c" "$q/libunicode.c" \
        -sALLOW_MEMORY_GROWTH -sALLOW_TABLE_GROWTH -Wno-everything \
        -o "$out/kuijs_tests_$variant.js"
    node "$out/kuijs_tests_$variant.js"
done
