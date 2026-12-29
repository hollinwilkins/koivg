add_executable(
  kuilayout_tests
  kuilayout_tests.c
)

add_test(
  NAME kuilayout_tests
  COMMAND kuilayout_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(kuilayout_tests PRIVATE unity)
target_link_libraries(kuilayout_tests PRIVATE koivg_headers)
