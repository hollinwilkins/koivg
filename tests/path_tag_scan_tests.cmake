add_executable(
  path_tag_scan_tests
  path_tag_scan_tests.c
)

add_test(
  NAME path_tag_scan_tests
  COMMAND path_tag_scan_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(path_tag_scan_tests PRIVATE unity)
target_link_libraries(path_tag_scan_tests PRIVATE koivg_headers)
