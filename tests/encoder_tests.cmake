add_executable(
  encoder_tests
  encoder_tests.c
)

add_test(
  NAME encoder_tests
  COMMAND encoder_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(encoder_tests PRIVATE unity)
target_link_libraries(encoder_tests PRIVATE koivg_headers)
