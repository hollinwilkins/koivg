add_executable(
  backend_tests
  backend_tests.c
)

add_test(
  NAME backend_tests
  COMMAND backend_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(backend_tests PRIVATE unity)
target_link_libraries(backend_tests PRIVATE koivg_headers)
if(NOT WIN32)
  find_package(Threads REQUIRED)
  target_link_libraries(backend_tests PRIVATE Threads::Threads)
endif()
