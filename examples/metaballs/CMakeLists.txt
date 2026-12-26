# metaballs: a field of drifting metaballs, each group one coverage shader's
# shape (smooth unions of its discs' distances), in a native window (Metal,
# WebGPU, Vulkan, GL, the CPU; examples/present) or, built for the web (the
# wasm presets), in a page (metaballs.html).

set(KVG_PRESENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../present")
set(METABALLS_SOURCES main.c "${KVG_PRESENT_DIR}/kvg_present.c")

if (EMSCRIPTEN)
  add_executable(metaballs ${METABALLS_SOURCES})
  set_target_properties(metaballs PROPERTIES SUFFIX ".html")
  target_include_directories(metaballs PRIVATE "${KVG_PRESENT_DIR}")
  target_link_libraries(metaballs PRIVATE koivg_web)
  target_compile_options(metaballs PRIVATE "--use-port=contrib.glfw3")
  target_link_options(metaballs PRIVATE
    "--use-port=contrib.glfw3"
    "-sINITIAL_MEMORY=256MB"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sSTACK_SIZE=8MB"
    "-sENVIRONMENT=web"
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
  set_property(TARGET metaballs APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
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
  list(APPEND METABALLS_SOURCES "${KVG_PRESENT_DIR}/kvg_present_metal.m")
endif()
add_executable(metaballs ${METABALLS_SOURCES})
target_include_directories(metaballs PRIVATE "${KVG_PRESENT_DIR}")
target_link_libraries(metaballs PRIVATE koivg_headers glfw libpng)
if (APPLE)
  target_link_libraries(metaballs PRIVATE "-framework Cocoa" "-framework Metal" "-framework QuartzCore")
elseif (UNIX)
  target_link_libraries(metaballs PRIVATE m pthread dl)
endif()
