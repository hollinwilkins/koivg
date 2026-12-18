add_executable(
  strip_tests
  strip_tests.c
)

add_test(
  NAME strip_tests
  COMMAND strip_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(strip_tests PRIVATE unity)
target_link_libraries(strip_tests PRIVATE koivg_headers)
