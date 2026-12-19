if (EMSCRIPTEN)
  add_library(libpng INTERFACE)
  target_compile_options(libpng INTERFACE "SHELL:--use-port=libpng")
  target_link_options(libpng INTERFACE "SHELL:--use-port=libpng")
else()
  include(FetchContent)
  set(FETCHCONTENT_QUIET FALSE)

  set(PNG_TESTS OFF CACHE BOOL "Build the libpng tests" FORCE)
  set(PNG_TOOLS OFF CACHE BOOL "Build the libpng tools" FORCE)

  FetchContent_Declare(
    libpng
    GIT_REPOSITORY https://github.com/pnggroup/libpng
    GIT_TAG v1.6.58
    GIT_SHALLOW true
    GIT_PROGRESS true
  )
  FetchContent_MakeAvailable(libpng)

  # do not compile libpng by default, only if linked against by project
  set_property(DIRECTORY "${libpng_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL true)

  add_library(libpng ALIAS png_static)
endif()
