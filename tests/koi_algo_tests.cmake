add_executable(
  koi_algo_tests
  koi_algo_tests.c
)

add_test(
  NAME koi_algo_tests
  COMMAND koi_algo_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(koi_algo_tests PRIVATE unity)
target_link_libraries(koi_algo_tests PRIVATE koivg_headers)
