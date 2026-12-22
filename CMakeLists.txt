cmake_minimum_required(VERSION 3.27)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# koicc (from dependencies/koicc) compiles koi's device code and links the koi
# runtime. It must be chosen before project(); not under Emscripten.
option(KOIVG_KOICC "Build koicc from dependencies/koicc and compile with it" ON)
if (KOIVG_KOICC AND NOT CMAKE_TOOLCHAIN_FILE)
  include(Koicc)
endif()

project(koivg)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(KOIVG_INCLUDE_ALL_EXAMPLES "Build all examples" ON)
option(KOIVG_INCLUDE_TESTS "Build Test Suite" OFF)
option(KOIVG_WEBGPU "Use the WebGPU backend (wgpu-native, or Dawn under Emscripten)" ON)

if (APPLE)
  enable_language(OBJC)
endif()

# used for generating compile_commands.json that work with clangd
if (KOIVG_COMPILE_COMMANDS)
    set(CMAKE_EXPORT_COMPILE_COMMANDS on)
endif()

if (KOIVG_WEBGPU)
  if (EMSCRIPTEN)
    include(Dawn)
  else()
    include(WgpuNative)
    if (COMMAND KoiccWebGPU)
      KoiccWebGPU("${wgpu_native_SOURCE_DIR}/include")
    endif()
  endif()
endif()

include(KoiVG)

# kuijs.h's: quickjs-ng and libffi
include(QuickJS)

# hw updated with koivg.h and koivg's kernels for every backend
# (tools/export_hw.py): cmake --build <dir> --target export_hw
if (KOIVG_KOICC AND DEFINED KOIVG_KOICC_SOURCE_DIR)
  find_package(Python3 COMPONENTS Interpreter)
  set(_export_hw_args --koicc "${CMAKE_C_COMPILER}")
  if (KOIVG_WEBGPU AND NOT EMSCRIPTEN)
    list(APPEND _export_hw_args --webgpu-include "${wgpu_native_SOURCE_DIR}/include")
  endif()
  add_custom_target(export_hw
    COMMAND Python3::Interpreter tools/export_hw.py ${_export_hw_args}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Updating dependencies/hw with koivg"
    VERBATIM)
endif()

# API reference: cmake --build <dir> --target docs, into build-docs/html
find_package(Doxygen QUIET)
if (DOXYGEN_FOUND)
  add_custom_target(docs
    COMMAND Doxygen::doxygen docs/Doxyfile
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Generating the API reference into build-docs/html"
    VERBATIM)
endif()

# not under Emscripten: the harness opens a desktop window
if (KOIVG_INCLUDE_ALL_EXAMPLES AND NOT EMSCRIPTEN)
  add_subdirectory("examples/glfw3-harness")
endif()

# kui hosted in raylib (hosts/raylib: kui_raylib.h, and kui-raylib)
option(KOIVG_RAYLIB "Build kui's raylib host and its example (fetches raylib)" ON)
if (KOIVG_RAYLIB AND KOIVG_INCLUDE_ALL_EXAMPLES AND NOT EMSCRIPTEN)
  add_subdirectory("hosts/raylib")
endif()

if (KOIVG_INCLUDE_TESTS)
  enable_testing()

  # Unity, vendored in hw (dependencies/hw/dependencies/unity)
  add_library(unity STATIC "dependencies/hw/dependencies/unity/unity.c")
  target_include_directories(unity PUBLIC "dependencies/hw/dependencies/unity")
  target_compile_definitions(unity PUBLIC UNITY_SUPPORT_64)
  add_subdirectory("tests")
endif()
