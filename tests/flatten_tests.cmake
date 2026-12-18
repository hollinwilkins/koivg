add_executable(
  flatten_tests
  flatten_tests.c
)

add_test(
  NAME flatten_tests
  COMMAND flatten_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(flatten_tests PRIVATE unity)
target_link_libraries(flatten_tests PRIVATE koivg_headers)
