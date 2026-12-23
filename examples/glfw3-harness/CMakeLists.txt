# glfw3-harness: shows a koivg test scene in a GLFW window (see main.c).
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

add_executable(
  glfw3-harness
  main.c
  scenes.c
  tiger.c
  layz_demo.c
  kui_demo.c
  kui_js_demo.c
)
include(LibPNG)
target_link_libraries(glfw3-harness PRIVATE koivg_headers glfw libpng kuijs_deps)
target_compile_definitions(glfw3-harness PRIVATE KUI_JS_DEMO="${CMAKE_CURRENT_SOURCE_DIR}/kui_demo.jsx"
  KUI_JS_FORM="${CMAKE_CURRENT_SOURCE_DIR}/kui_form.jsx"
  KUI_JS_LAYOUT="${CMAKE_CURRENT_SOURCE_DIR}/kui_layout.jsx")
