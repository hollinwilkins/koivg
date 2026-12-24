# _koivg, koivg for Python (src/koivg_module.c), built into koivg_manim/ for
# Manim's backends there. Configure with the Python Manim runs on:
#   cmake -B build-release -DKOIVG_MANIM=ON -DPython3_EXECUTABLE=integrations/manim/.venv-ce/bin/python

find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Module)

Python3_add_library(_koivg MODULE WITH_SOABI src/koivg_module.c)
target_link_libraries(_koivg PRIVATE koivg_headers)
if (APPLE)
  target_link_libraries(_koivg PRIVATE "-framework Foundation" "-framework Metal" "-framework QuartzCore")
endif()
set_target_properties(_koivg PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/koivg_manim"
  LIBRARY_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/koivg_manim"
  LIBRARY_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_SOURCE_DIR}/koivg_manim")
