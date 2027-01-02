# koivg on the web (Emscripten), built by emcc: koicc only generates its
# kernels (koicc --koi-emit, for WebGPU, WebGL 2 and the CPU) into the build,
# and emcc compiles them with the Koi runtime (dependencies/koicc's koi.h).
# A program links koivg_web, defines KOIVG_IMPLEMENTATION (and hw's
# libraries') in one file as it would natively, and gets what koicc's link
# would add: emdawnwebgpu, WebGL 2 and JSPI (its blocking calls, below main).
#
#   cmake --preset wasm && cmake --build build-wasm --target kuiapp
#
# Needs KOIVG_KOICC (KoiccBuild.cmake's koicc, for the host).

set(_kvgweb "${CMAKE_BINARY_DIR}/koivg-web")
set(_kvgweb_koicc_dir "${CMAKE_SOURCE_DIR}/dependencies/koicc")
file(MAKE_DIRECTORY "${_kvgweb}")

# the file the kernels are generated from: koivg's implementation, as
# tools/export_hw.py's
file(WRITE "${_kvgweb}/koivg.c.in" "\
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#define KOIVG_IMPLEMENTATION
#include \"koivg.h\"
")
configure_file("${_kvgweb}/koivg.c.in" "${_kvgweb}/koivg.c" COPYONLY)
file(WRITE "${_kvgweb}/koi-runtime.c.in" "#define KOI_HOOKS\n#define KOI_IMPLEMENTATION\n#include <koi.h>\n")
configure_file("${_kvgweb}/koi-runtime.c.in" "${_kvgweb}/koi-runtime.c" COPYONLY)
# (koicc's koi.h alone, ahead of hw's: dependencies/koicc is a system
# include already, which hw's directory comes before)
configure_file("${_kvgweb_koicc_dir}/koi.h" "${_kvgweb}/include/koi.h" COPYONLY)

# (gles30?: what WebGL 2 can't take, such as pixel-local storage, left out;
# KOI_HOSTCC=emcc: generated for wasm32's pointers and longs)
add_custom_command(
  OUTPUT "${_kvgweb}/koivg.koi.c" "${_kvgweb}/koi-link.c"
  COMMAND ${CMAKE_COMMAND} -E env "KOI_HOSTCC=${CMAKE_C_COMPILER}"
    "${KOIVG_KOICC}" -O2 "--koi-backends=webgpu,gles30?,cpu" -MMD
    "-I${_kvgweb}/include" "-I${CMAKE_SOURCE_DIR}" "-I${CMAKE_SOURCE_DIR}/dependencies/hw"
    "-I${CMAKE_SOURCE_DIR}/dependencies/hw/dependencies/kb" "-I${_kvgweb_koicc_dir}"
    --koi-emit=. koivg.c
  DEPENDS "${_kvgweb}/koivg.c" "${CMAKE_SOURCE_DIR}/koivg.h" "${CMAKE_SOURCE_DIR}/koivg_segsort.h" "${KOIVG_KOICC}"
  DEPFILE "${_kvgweb}/koi-link.d"
  WORKING_DIRECTORY "${_kvgweb}"
  COMMENT "koicc: koivg's kernels for the web"
  VERBATIM)

add_library(koivg_web OBJECT
  "${_kvgweb}/koivg.koi.c" "${_kvgweb}/koi-link.c" "${_kvgweb}/koi-runtime.c")
target_include_directories(koivg_web BEFORE PUBLIC "${_kvgweb}/include")
target_compile_definitions(koivg_web PUBLIC KOI_NO_GLES20)
target_compile_options(koivg_web PRIVATE -O2 -Wno-everything)
target_link_libraries(koivg_web PUBLIC koivg_headers dawn)
# (emdawnwebgpu's C++: linked as em++ would)
target_link_options(koivg_web PUBLIC
  -sDEFAULT_TO_CXX
  -sJSPI
  "SHELL:--post-js ${_kvgweb_koicc_dir}/driver/koi_jspi.js"
  -sJSPI_EXPORTS=koi__jspi_invocation
  -lGL
  -sMAX_WEBGL_VERSION=2)
