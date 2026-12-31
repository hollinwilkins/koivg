# kui_engine.h (integrations/engine): on Metal (macOS), on Vulkan (Linux), and with
# KOIVG_ENGINE_D3D11 on Direct3D 11 through DXVK (Linux; koicc's
# tools/fetch-deps.sh d3d11 first): the same tests, the engine's device and
# textures Direct3D 11's
if (APPLE)
  add_executable(
    engine_tests
    engine_tests.c
  )

  add_test(
    NAME engine_tests
    COMMAND engine_tests
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  )

  target_include_directories(engine_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../integrations/engine")
  target_link_libraries(engine_tests PRIVATE unity koivg_headers kuijs_deps)

  # (the same on koivg's hybrid backend, Direct3D 11's: its draws alone)
  add_executable(
    engine_tests_hybrid
    engine_tests.c
  )

  add_test(
    NAME engine_tests_hybrid
    COMMAND engine_tests_hybrid
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  )

  target_compile_definitions(engine_tests_hybrid PRIVATE KUE_HYBRID=1)
  target_include_directories(engine_tests_hybrid PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../integrations/engine")
  target_link_libraries(engine_tests_hybrid PRIVATE unity koivg_headers kuijs_deps)
endif()

# On GL (where the harness's GLFW is): a hidden window's OpenGL 3.3 core
# context the engine's, as an engine's GL context (Unity's WebGL 2) is
if (TARGET glfw)
  add_executable(
    engine_tests_gl
    engine_tests.c
  )

  add_test(
    NAME engine_tests_gl
    COMMAND engine_tests_gl
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  )

  target_compile_definitions(engine_tests_gl PRIVATE ENGINE_TESTS_GL)
  target_include_directories(engine_tests_gl PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../integrations/engine")
  target_link_libraries(engine_tests_gl PRIVATE unity koivg_headers kuijs_deps glfw)
  if (APPLE)
    target_link_libraries(engine_tests_gl PRIVATE "-framework Cocoa" "-framework OpenGL" "-framework IOKit")
  endif()
endif()

# On Vulkan (Linux): a device the test makes as an engine does (its own
# instance and VkDevice, with what Koi needs enabled), given to kui_engine.h
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(
    engine_tests_vulkan
    engine_tests.c
  )

  add_test(
    NAME engine_tests_vulkan
    COMMAND engine_tests_vulkan
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  )

  target_compile_definitions(engine_tests_vulkan PRIVATE ENGINE_TESTS_VULKAN)
  target_include_directories(engine_tests_vulkan PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../integrations/engine")
  target_link_libraries(engine_tests_vulkan PRIVATE unity koivg_headers kuijs_deps ${CMAKE_DL_LIBS})
endif()

option(KOIVG_ENGINE_D3D11 "engine_tests_d3d11: kui_engine.h on Direct3D 11 through DXVK (Linux)" OFF)
if (KOIVG_ENGINE_D3D11 AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(
    engine_tests_d3d11
    engine_tests.c
  )

  add_test(
    NAME engine_tests_d3d11
    COMMAND engine_tests_d3d11
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  )

  target_compile_definitions(engine_tests_d3d11 PRIVATE ENGINE_TESTS_D3D11)
  # (koicc: Direct3D 11 among Koi's backends, its device code for it;
  # lenient, d3d11?: kernels it can't run (the segmented sort's subgroup
  # ones: SM 5.0 has none) left off it, koivg choosing by its limits)
  target_compile_options(engine_tests_d3d11 PRIVATE "--koi-backends=vulkan,cpu,d3d11?")
  target_link_options(engine_tests_d3d11 PRIVATE "--koi-backends=vulkan,cpu,d3d11?")
  target_include_directories(engine_tests_d3d11 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../integrations/engine")
  target_link_libraries(engine_tests_d3d11 PRIVATE unity koivg_headers kuijs_deps)
endif()
