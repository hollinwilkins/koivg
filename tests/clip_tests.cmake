add_executable(
  clip_tests
  clip_tests.c
)

add_test(
  NAME clip_tests
  COMMAND clip_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(clip_tests PRIVATE unity)
target_link_libraries(clip_tests PRIVATE koivg_headers)
