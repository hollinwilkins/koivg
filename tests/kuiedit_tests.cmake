add_executable(
  kuiedit_tests
  kuiedit_tests.c
)

add_test(
  NAME kuiedit_tests
  COMMAND kuiedit_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(kuiedit_tests PRIVATE unity)
target_link_libraries(kuiedit_tests PRIVATE koivg_headers)
target_link_libraries(kuiedit_tests PRIVATE kuijs_deps)
