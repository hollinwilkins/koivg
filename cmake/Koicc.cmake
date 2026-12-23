# Build koicc from dependencies/koicc and compile everything with it.
#
# Included before project(), since that's when CMAKE_C_COMPILER must be set.
# koicc is built without Dawn (KOI_WEBGPU=OFF): koivg links wgpu-native, and
# KoiccWebGPU() points koicc at its webgpu.h once it has been fetched.

include("${CMAKE_CURRENT_LIST_DIR}/KoiccBuild.cmake")

set(CMAKE_C_COMPILER "${KOIVG_KOICC}")

# Compile and link against the webgpu.h in DIR (and link no WebGPU library
# of koicc's own). koicc compiles its runtime at link time, so links need it too.
function(KoiccWebGPU dir)
    # C only: OBJC sources still go to the system compiler
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:--koi-webgpu-include=${dir}>")
    add_link_options("$<$<LINK_LANGUAGE:C>:--koi-webgpu-include=${dir}>")
endfunction()
