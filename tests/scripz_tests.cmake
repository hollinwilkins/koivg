add_executable(
  scripz_tests
  scripz_tests.c
)

add_test(
  NAME scripz_tests
  COMMAND scripz_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(scripz_tests PRIVATE unity)
target_link_libraries(scripz_tests PRIVATE koivg_headers)
