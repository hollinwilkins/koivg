# kuiapp: any kui JSX app in a window (Metal, WebGPU, Vulkan, GL, the CPU;
# examples/present), or, built for the web (the wasm presets), in a page: kuiapp.html, the app, backend and data from its URL
# (?app=chart&backend=webgpu|gl|cpu&data=chart).

set(KVG_PRESENT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../present")
set(KVG_PRESENT_SOURCES "${KVG_PRESENT_DIR}/kvg_present.c")

if (EMSCRIPTEN)
  add_executable(kuiapp main.c ${KVG_PRESENT_SOURCES})
  set_target_properties(kuiapp PROPERTIES SUFFIX ".html")
  target_include_directories(kuiapp PRIVATE "${KVG_PRESENT_DIR}")
  target_link_libraries(kuiapp PRIVATE koivg_web kuijs_deps)
  # GLFW (Emscripten's port: a canvas that fills the page), the fonts and
  # apps in its files
  target_compile_options(kuiapp PRIVATE "--use-port=contrib.glfw3")
  target_link_options(kuiapp PRIVATE
    "--use-port=contrib.glfw3"
    # (scriblz's: koivg's arenas made up front, and deep frames; growth to
    # Emscripten's 2 GB: koi's device pointers on wasm32 live past the
    # maximum, which can't be past 3 GB)
    "-sINITIAL_MEMORY=512MB"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sSTACK_SIZE=16MB"
    "-sENVIRONMENT=web"
    # (the page's file system: a host puts the app's files in it, the VS Code
    # extension's preview; ccall: its kuiapp_open, another app)
    "-sEXPORTED_RUNTIME_METHODS=FS,ccall"
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/shell.html"
    "--preload-file=${PROJECT_SOURCE_DIR}/tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf@/fonts/OpenSans.ttf"
    "--preload-file=${PROJECT_SOURCE_DIR}/examples/apps@/apps"
    # (the layout editor: ?app=/tools/layout-editor/editor.jsx)
    "--preload-file=${PROJECT_SOURCE_DIR}/tools/layout-editor@/tools/layout-editor"
    # (pixel.jsx's @font-face files, where its relative urls lead)
    "--preload-file=${PROJECT_SOURCE_DIR}/tests/assets/fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf@/tests/assets/fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf"
    "--preload-file=${PROJECT_SOURCE_DIR}/tests/assets/fonts/5by7/5by7.ttf@/tests/assets/fonts/5by7/5by7.ttf"
    "--preload-file=${PROJECT_SOURCE_DIR}/tests/assets/texture-ui/UI.png@/tests/assets/texture-ui/UI.png"
    "--preload-file=${PROJECT_SOURCE_DIR}/tests/assets/texture-ui/UI.json@/tests/assets/texture-ui/UI.json")
  set_property(TARGET kuiapp APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
  # (the files it packs: a change repacks them)
  file(GLOB kuiapp_packed CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/examples/apps/*" "${PROJECT_SOURCE_DIR}/tools/layout-editor/*")
  set_property(TARGET kuiapp APPEND PROPERTY LINK_DEPENDS ${kuiapp_packed}
    "${PROJECT_SOURCE_DIR}/tests/assets/texture-ui/UI.png"
    "${PROJECT_SOURCE_DIR}/tests/assets/texture-ui/UI.json"
    "${PROJECT_SOURCE_DIR}/tests/assets/fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf"
    "${PROJECT_SOURCE_DIR}/tests/assets/fonts/5by7/5by7.ttf")
  target_compile_definitions(kuiapp PRIVATE KUIAPP_FONT="/fonts/OpenSans.ttf")
  return()
endif()

if (NOT TARGET glfw)
  find_package(glfw3 3.3 CONFIG QUIET)
  if (NOT glfw3_FOUND)
    include(FetchContent)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(glfw)
  endif()
endif()
if (NOT TARGET libpng)
  include(LibPNG)
endif()

if (APPLE)
  list(APPEND KVG_PRESENT_SOURCES "${KVG_PRESENT_DIR}/kvg_present_metal.m")
endif()

add_executable(kuiapp main.c ${KVG_PRESENT_SOURCES})
target_include_directories(kuiapp PRIVATE "${KVG_PRESENT_DIR}")
target_link_libraries(kuiapp PRIVATE koivg_headers glfw libpng kuijs_deps)
if (APPLE)
  target_link_libraries(kuiapp PRIVATE "-framework Cocoa" "-framework Metal" "-framework QuartzCore")
endif()
target_compile_definitions(kuiapp PRIVATE
  KUIAPP_FONT="${PROJECT_SOURCE_DIR}/tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf")
