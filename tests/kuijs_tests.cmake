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

# the ffi module with typed adapters alone (no libffi: as on WASI)
add_executable(
  kuijs_adapters_tests
  kuijs_tests.c
)

add_test(
  NAME kuijs_adapters_tests
  COMMAND kuijs_adapters_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_compile_definitions(kuijs_adapters_tests PRIVATE KUIJS_FFI_ADAPTERS_ONLY)
target_link_libraries(kuijs_adapters_tests PRIVATE unity)
target_link_libraries(kuijs_adapters_tests PRIVATE koivg_headers)
target_link_libraries(kuijs_adapters_tests PRIVATE kuijs_deps)
