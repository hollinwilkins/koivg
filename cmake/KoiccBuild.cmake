# Build koicc from dependencies/koicc (the host's): KOIVG_KOICC its path.
# For Koicc.cmake (koicc as the native compiler) and KoiccEmscripten.cmake
# (koicc driving emcc). KOIVG_ROOT: koivg's checkout; KOIVG_KOICC_BINARY_DIR
# where it's built.
if (NOT DEFINED KOIVG_ROOT)
    set(KOIVG_ROOT "${CMAKE_SOURCE_DIR}")
endif()
if (NOT DEFINED KOIVG_KOICC_BINARY_DIR)
    set(KOIVG_KOICC_BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/koicc-build")
endif()
set(KOIVG_KOICC_SOURCE_DIR "${KOIVG_ROOT}/dependencies/koicc")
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

