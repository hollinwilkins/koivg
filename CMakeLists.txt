cmake_minimum_required(VERSION 3.27)
project(koivg)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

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
  endif()
endif()

include(KoiVG)

if (KOIVG_INCLUDE_TESTS)
  enable_testing()

  add_subdirectory("dependencies/unity")
  add_subdirectory("tests")
endif()
