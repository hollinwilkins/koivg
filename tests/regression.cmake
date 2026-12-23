# regression: draws scriblz's scenes and the harness's and compares them
# with their goldens (tests/regression/screenshots); see regression/main.c.
add_executable(
  regression
  regression/main.c
  regression/scenes.c
  ${CMAKE_SOURCE_DIR}/examples/glfw3-harness/scenes.c
  ${CMAKE_SOURCE_DIR}/examples/glfw3-harness/tiger.c
  ${CMAKE_SOURCE_DIR}/examples/glfw3-harness/layz_demo.c
  ${CMAKE_SOURCE_DIR}/examples/glfw3-harness/kui_demo.c
  ${CMAKE_SOURCE_DIR}/examples/glfw3-harness/kui_js_demo.c
)

if (NOT TARGET libpng)
  include(LibPNG)
endif()

target_include_directories(regression PRIVATE regression ${CMAKE_SOURCE_DIR}/examples/glfw3-harness)
target_link_libraries(regression PRIVATE koivg_headers libpng kuijs_deps)
target_compile_definitions(regression PRIVATE KUI_JS_DEMO="${CMAKE_SOURCE_DIR}/examples/glfw3-harness/kui_demo.jsx"
  KUI_JS_FORM="${CMAKE_SOURCE_DIR}/examples/glfw3-harness/kui_form.jsx"
  KUI_JS_LAYOUT="${CMAKE_SOURCE_DIR}/examples/glfw3-harness/kui_layout.jsx")

add_test(
  NAME regression
  COMMAND regression
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)
