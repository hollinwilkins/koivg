# Build koicc from dependencies/koicc and compile everything with it.
#
# Included before project(), since that's when CMAKE_C_COMPILER must be set.
# koicc is built without Dawn (KOI_WEBGPU=OFF): koivg links wgpu-native, and
# KoiccWebGPU() points koicc at its webgpu.h once it has been fetched.

set(KOIVG_KOICC_SOURCE_DIR "${CMAKE_SOURCE_DIR}/dependencies/koicc")
set(KOIVG_KOICC_BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/koicc-build")
set(KOIVG_KOICC "${KOIVG_KOICC_BINARY_DIR}/bin/koicc")

if (NOT EXISTS "${KOIVG_KOICC_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "[koicc] ${KOIVG_KOICC_SOURCE_DIR} is empty: run git submodule update --init")
endif()

# koicc builds with its own pinned Clang, so don't hand it ours
set(_koicc_env ${CMAKE_COMMAND} -E env --unset=CC --unset=CXX)

message(STATUS "[koicc] configuring ${KOIVG_KOICC_BINARY_DIR}")
execute_process(
    COMMAND ${_koicc_env} ${CMAKE_COMMAND}
        -S "${KOIVG_KOICC_SOURCE_DIR}"
        -B "${KOIVG_KOICC_BINARY_DIR}"
        -DCMAKE_BUILD_TYPE=Release
        -DKOI_WEBGPU=OFF
        -DKOI_BUILD_TESTS=OFF
        -DKOI_BUILD_PLUGIN=OFF
    RESULT_VARIABLE _koicc_result
)
if (NOT _koicc_result EQUAL 0)
    message(FATAL_ERROR "[koicc] configure failed (${_koicc_result})")
endif()

message(STATUS "[koicc] building (the first build takes a while)")
execute_process(
    COMMAND ${_koicc_env} ${CMAKE_COMMAND} --build "${KOIVG_KOICC_BINARY_DIR}" --target koicc koi-device koi-header
    RESULT_VARIABLE _koicc_result
)
if (NOT _koicc_result EQUAL 0)
    message(FATAL_ERROR "[koicc] build failed (${_koicc_result})")
endif()

# koicc links with -L to its lib/, which a build without the plugin leaves out
file(MAKE_DIRECTORY "${KOIVG_KOICC_BINARY_DIR}/lib")

set(CMAKE_C_COMPILER "${KOIVG_KOICC}")

# Compile and link against the webgpu.h in DIR (and link no WebGPU library
# of koicc's own). koicc compiles its runtime at link time, so links need it too.
function(KoiccWebGPU dir)
    # C only: OBJC sources still go to the system compiler
    add_compile_options("$<$<COMPILE_LANGUAGE:C>:--koi-webgpu-include=${dir}>")
    add_link_options("$<$<LINK_LANGUAGE:C>:--koi-webgpu-include=${dir}>")
endfunction()
