add_executable(
  brush_tests
  brush_tests.c
)

add_test(
  NAME brush_tests
  COMMAND brush_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(brush_tests PRIVATE unity)
target_link_libraries(brush_tests PRIVATE koivg_headers)
