add_executable(
  draw_tag_scan_tests
  draw_tag_scan_tests.c
)

add_test(
  NAME draw_tag_scan_tests
  COMMAND draw_tag_scan_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(draw_tag_scan_tests PRIVATE unity)
target_link_libraries(draw_tag_scan_tests PRIVATE koivg_headers)
