# kui in raylib (kui_raylib.h), and its example: kui-raylib, a raylib scene
# with a kui panel over it (JSX, or C's immediate API: --immediate); and
# kui-run, any JSX app with JSON data. Uses an
# installed raylib (find_package), else fetches raylib 5.5.

find_package(raylib 5.5 CONFIG QUIET)
if (NOT raylib_FOUND)
  include(FetchContent)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE
  )
  FetchContent_MakeAvailable(raylib)
endif()

add_library(kui_raylib INTERFACE)
target_include_directories(kui_raylib INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(kui_raylib INTERFACE raylib)

add_executable(kui-raylib example/main.c)
target_link_libraries(kui-raylib PRIVATE koivg_headers kui_raylib kuijs_deps)
target_compile_definitions(kui-raylib PRIVATE
  KUI_RAYLIB_APP="${CMAKE_CURRENT_SOURCE_DIR}/example/app.jsx"
  KUI_RAYLIB_STYLE="${CMAKE_CURRENT_SOURCE_DIR}/example/style.css"
  KUI_RAYLIB_FONT="${PROJECT_SOURCE_DIR}/tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf")

# kui-run: any kui JSX app in a window, with a JSON file of data for it
# (hosts/raylib/run/main.c's header says how)
add_executable(kui-run run/main.c)
target_link_libraries(kui-run PRIVATE koivg_headers kui_raylib kuijs_deps)
target_compile_definitions(kui-run PRIVATE
  KUI_RUN_FONT="${PROJECT_SOURCE_DIR}/tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf")
