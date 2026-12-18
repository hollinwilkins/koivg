add_executable(
  draw_tests
  draw_tests.c
)

add_test(
  NAME draw_tests
  COMMAND draw_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(draw_tests PRIVATE unity)
target_link_libraries(draw_tests PRIVATE koivg_headers)
