cmake_minimum_required(VERSION 3.27)
project(koivg)

add_library(
    koivg OBJECT
    koivg.h
)
# koivg.h is a header file, but it needs to compile as C
set_source_files_properties(koivg.h PROPERTIES LANGUAGE C)

target_compile_definitions(
    koivg PRIVATE

    # feature flags
)

add_library(koivg_headers INTERFACE)
target_include_directories(
    koivg_headers INTERFACE
    "${CMAKE_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/dependencies/hw"
)

target_include_directories(
    koivg_headers SYSTEM INTERFACE
    "${CMAKE_SOURCE_DIR}/dependencies/b_stacktrace"
    "${CMAKE_SOURCE_DIR}/dependencies/hw/dependencies/kb"
    "${CMAKE_SOURCE_DIR}/dependencies/hw/dependencies/stb"
    "${CMAKE_SOURCE_DIR}/dependencies/koicc"
)

target_include_directories(
    koivg PUBLIC
    "${CMAKE_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/dependencies/hw"
)

target_include_directories(
    koivg SYSTEM PUBLIC
    "${CMAKE_SOURCE_DIR}/dependencies/b_stacktrace"
    "${CMAKE_SOURCE_DIR}/dependencies/hw/dependencies/kb"
    "${CMAKE_SOURCE_DIR}/dependencies/hw/dependencies/stb"
    "${CMAKE_SOURCE_DIR}/dependencies/koicc"
)

if (KOIVG_WEBGPU)
  if (EMSCRIPTEN)
    target_link_libraries(koivg PUBLIC dawn)
    target_link_libraries(koivg_headers INTERFACE dawn)
  else()
    target_link_libraries(koivg PUBLIC wgpu_native)
    target_link_libraries(koivg_headers INTERFACE wgpu_native)
  endif()
endif()
