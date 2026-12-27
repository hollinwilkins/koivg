# solar: the solar system drawn by koivg, in a native window (Metal, WebGPU,
# Vulkan, GL, the CPU; examples/present) or, built for the web (the wasm
# presets), in a page (solar.html). Its labels in Open Sans.

set(KVG_PRESENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../present")
set(SOLAR_SOURCES main.c "${KVG_PRESENT_DIR}/kvg_present.c")
set(SOLAR_FONT_FILE "${PROJECT_SOURCE_DIR}/tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf")

if (EMSCRIPTEN)
  add_executable(solar ${SOLAR_SOURCES})
  set_target_properties(solar PROPERTIES SUFFIX ".html")
  target_include_directories(solar PRIVATE "${KVG_PRESENT_DIR}")
  target_link_libraries(solar PRIVATE koivg_web)
  target_compile_options(solar PRIVATE "--use-port=contrib.glfw3")
  target_link_options(solar PRIVATE
    "--use-port=contrib.glfw3"
    "-sINITIAL_MEMORY=256MB"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sSTACK_SIZE=8MB"
    "-sENVIRONMENT=web"
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/shell.html"
    "--preload-file=${SOLAR_FONT_FILE}@/fonts/OpenSans.ttf")
  set_property(TARGET solar APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
  target_compile_definitions(solar PRIVATE SOLAR_FONT="/fonts/OpenSans.ttf")
  return()
endif()

if (NOT TARGET glfw)
  find_package(glfw3 3.3 CONFIG QUIET)
  if (NOT glfw3_FOUND)
    include(FetchContent)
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
  list(APPEND SOLAR_SOURCES "${KVG_PRESENT_DIR}/kvg_present_metal.m")
endif()
add_executable(solar ${SOLAR_SOURCES})
target_include_directories(solar PRIVATE "${KVG_PRESENT_DIR}")
target_link_libraries(solar PRIVATE koivg_headers glfw libpng)
if (APPLE)
  target_link_libraries(solar PRIVATE "-framework Cocoa" "-framework Metal" "-framework QuartzCore")
elseif (UNIX)
  target_link_libraries(solar PRIVATE m pthread dl)
endif()
target_compile_definitions(solar PRIVATE SOLAR_FONT="${SOLAR_FONT_FILE}")
