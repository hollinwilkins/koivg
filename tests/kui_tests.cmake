add_executable(
  kui_tests
  kui_tests.c
)

add_test(
  NAME kui_tests
  COMMAND kui_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(kui_tests PRIVATE unity)
target_link_libraries(kui_tests PRIVATE koivg_headers)
