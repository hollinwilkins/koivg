add_executable(
  coverage_tag_scan_tests
  coverage_tag_scan_tests.c
)

add_test(
  NAME coverage_tag_scan_tests
  COMMAND coverage_tag_scan_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(coverage_tag_scan_tests PRIVATE unity)
target_link_libraries(coverage_tag_scan_tests PRIVATE koivg_headers)
