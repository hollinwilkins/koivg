add_executable(
  otf_tests
  otf_tests.c
)

add_test(
  NAME otf_tests
  COMMAND otf_tests
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

target_link_libraries(otf_tests PRIVATE unity)
target_link_libraries(otf_tests PRIVATE koivg_headers)

# libpng: UI.png and the CBDT strikes' PNGs
if (NOT TARGET libpng)
  include(LibPNG)
endif()
target_link_libraries(otf_tests PRIVATE libpng)

# stb_truetype is only the reference the tests compare against
target_include_directories(otf_tests SYSTEM PRIVATE "${CMAKE_SOURCE_DIR}/dependencies/hw/dependencies/stb")
