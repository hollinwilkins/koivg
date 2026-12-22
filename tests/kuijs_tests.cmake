add_executable(
  kuijs_tests
  kuijs_tests.c
)

add_test(
  NAME kuijs_tests
  COMMAND kuijs_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(kuijs_tests PRIVATE unity)
target_link_libraries(kuijs_tests PRIVATE koivg_headers)
target_link_libraries(kuijs_tests PRIVATE kuijs_deps)
