# glfw3-harness: shows a koivg test scene in a GLFW window, on any of the
# presenter's backends (see main.c).
# Uses an installed GLFW 3 (find_package), else fetches GLFW 3.4; writes
# PNGs with libpng (cmake/LibPNG.cmake, as scriblz does: 16-bit HDR PNGs).

find_package(glfw3 3.3 CONFIG QUIET)
if (NOT glfw3_FOUND)
  include(FetchContent)
  set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(glfw)
endif()

# windowed, frames go straight into the window (examples/present)
set(KVG_PRESENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../present")
set(KVG_PRESENT_SOURCES "${KVG_PRESENT_DIR}/kvg_present.c")
if (APPLE)
  list(APPEND KVG_PRESENT_SOURCES "${KVG_PRESENT_DIR}/kvg_present_metal.m")
endif()

add_executable(
  glfw3-harness
  main.c
  scenes.c
  tiger.c
  layz_demo.c
  kui_demo.c
  kui_js_demo.c
  ${KVG_PRESENT_SOURCES}
)
if (NOT TARGET libpng)
  include(LibPNG)
endif()
target_include_directories(glfw3-harness PRIVATE "${KVG_PRESENT_DIR}")
target_link_libraries(glfw3-harness PRIVATE koivg_headers glfw libpng kuijs_deps)
if (APPLE)
  target_link_libraries(glfw3-harness PRIVATE "-framework Cocoa" "-framework Metal" "-framework QuartzCore")
endif()
target_compile_definitions(glfw3-harness PRIVATE KUI_JS_DEMO="${CMAKE_CURRENT_SOURCE_DIR}/kui_demo.jsx"
  KUI_JS_FORM="${CMAKE_CURRENT_SOURCE_DIR}/kui_form.jsx"
  KUI_JS_LAYOUT="${PROJECT_SOURCE_DIR}/examples/apps/gallery.jsx")
