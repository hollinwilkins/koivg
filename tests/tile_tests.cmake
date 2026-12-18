add_executable(
  tile_tests
  tile_tests.c
)

add_test(
  NAME tile_tests
  COMMAND tile_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(tile_tests PRIVATE unity)
target_link_libraries(tile_tests PRIVATE koivg_headers)
