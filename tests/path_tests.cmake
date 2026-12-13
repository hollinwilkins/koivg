add_executable(
  path_tests
  path_tests.c
)

add_test(
  NAME path_tests
  COMMAND path_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(path_tests PRIVATE unity)
target_link_libraries(path_tests PRIVATE koivg_headers)
