# neon: Lumen Swarm, a twin-stick shooter drawn by koivg, in a native window
# (Metal, WebGPU, Vulkan, GL, the CPU; examples/present) or, built for the
# web (the wasm presets), in a page (neon.html). Its sounds are synthesized
# (synth.c) and played by miniaudio (fetched: a single header).

include(FetchContent)
FetchContent_Declare(
  miniaudio
  GIT_REPOSITORY https://github.com/mackron/miniaudio.git
  GIT_TAG 0.11.21
  GIT_SHALLOW TRUE
)
FetchContent_GetProperties(miniaudio)
if (NOT miniaudio_POPULATED)
  # (the header only: none of its own CMake)
  FetchContent_Populate(miniaudio)
endif()

set(KVG_PRESENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../present")
set(NEON_SOURCES main.c game.c synth.c "${KVG_PRESENT_DIR}/kvg_present.c")
set(NEON_FONT_FILE "${PROJECT_SOURCE_DIR}/tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf")

if (EMSCRIPTEN)
  add_executable(neon ${NEON_SOURCES})
  set_target_properties(neon PROPERTIES SUFFIX ".html")
  target_include_directories(neon PRIVATE "${KVG_PRESENT_DIR}" "${miniaudio_SOURCE_DIR}")
  target_link_libraries(neon PRIVATE koivg_web)
  target_compile_options(neon PRIVATE "--use-port=contrib.glfw3")
  target_link_options(neon PRIVATE
    "--use-port=contrib.glfw3"
    "-sINITIAL_MEMORY=256MB"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sSTACK_SIZE=8MB"
    "-sENVIRONMENT=web"
    # (its page: a canvas filling it, the arguments from its URL)
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/shell.html"
    "--preload-file=${NEON_FONT_FILE}@/fonts/IBMPlexMono.ttf")
  set_property(TARGET neon APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
  target_compile_definitions(neon PRIVATE NEON_FONT="/fonts/IBMPlexMono.ttf")
  return()
endif()

if (NOT TARGET glfw)
  find_package(glfw3 3.3 CONFIG QUIET)
  if (NOT glfw3_FOUND)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(glfw)
  endif()
endif()
if (NOT TARGET libpng)
  include(LibPNG)
endif()

if (APPLE)
  list(APPEND NEON_SOURCES "${KVG_PRESENT_DIR}/kvg_present_metal.m")
endif()
add_executable(neon ${NEON_SOURCES})
target_include_directories(neon PRIVATE "${KVG_PRESENT_DIR}" "${miniaudio_SOURCE_DIR}")
target_link_libraries(neon PRIVATE koivg_headers glfw libpng)
if (APPLE)
  target_link_libraries(neon PRIVATE "-framework Cocoa" "-framework Metal" "-framework QuartzCore"
    "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation")
elseif (UNIX)
  target_link_libraries(neon PRIVATE m pthread dl)
endif()
target_compile_definitions(neon PRIVATE NEON_FONT="${NEON_FONT_FILE}")
