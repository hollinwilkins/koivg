add_executable(simd_tests simd_tests.c)
target_compile_definitions(simd_tests PRIVATE HWSIMD_ENABLED)
target_link_libraries(simd_tests PRIVATE unity koivg_headers)
add_test(NAME simd_tests COMMAND simd_tests)

add_executable(simd_tests_scalar simd_tests.c)
target_link_libraries(simd_tests_scalar PRIVATE unity koivg_headers)
add_test(NAME simd_tests_scalar COMMAND simd_tests_scalar)
