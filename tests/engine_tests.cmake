# kui_engine.h (integrations/engine) on Metal
add_executable(
  engine_tests
  engine_tests.c
)

add_test(
  NAME engine_tests
  COMMAND engine_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_include_directories(engine_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../integrations/engine")
target_link_libraries(engine_tests PRIVATE unity koivg_headers kuijs_deps)
