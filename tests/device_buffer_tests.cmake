add_executable(
  device_buffer_tests
  device_buffer_tests.c
)

add_test(
  NAME device_buffer_tests
  COMMAND device_buffer_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(device_buffer_tests PRIVATE unity)
target_link_libraries(device_buffer_tests PRIVATE koivg_headers)
