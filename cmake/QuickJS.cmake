# quickjs-ng (dependencies/quickjs-ng) as a static library, and libffi, for
# kuijs.h: link kuijs_deps. KOIVG_FFI off: kuijs's ffi module left out
# (KUIJS_NO_FFI); no libffi: typed adapters alone (KUIJS_FFI_ADAPTERS_ONLY).
# Under Emscripten the ffi module calls through JS (no libffi).
set(_qjs "${CMAKE_CURRENT_LIST_DIR}/../dependencies/quickjs-ng")
if (NOT TARGET quickjs)
  # (quickjs.c through kuijs's wrapper: its look into closures,
  # KUIJS_CLOSURES)
  add_library(quickjs STATIC
    "${CMAKE_CURRENT_LIST_DIR}/../tools/kuijs/quickjs_kuijs.c"
    "${_qjs}/dtoa.c"
    "${_qjs}/libregexp.c"
    "${_qjs}/libunicode.c")
  target_include_directories(quickjs SYSTEM PUBLIC "${_qjs}")
  target_compile_definitions(quickjs PRIVATE _GNU_SOURCE PUBLIC KUIJS_CLOSURES)
  if (NOT WIN32)
    target_link_libraries(quickjs PUBLIC m ${CMAKE_DL_LIBS})
  endif()
  find_package(Threads)
  if (Threads_FOUND AND NOT EMSCRIPTEN)
    target_link_libraries(quickjs PUBLIC Threads::Threads)
  endif()
endif()

option(KOIVG_FFI "kuijs's ffi module (libffi)" ON)
if (NOT TARGET kuijs_deps)
  add_library(kuijs_deps INTERFACE)
  target_link_libraries(kuijs_deps INTERFACE quickjs)
  if (NOT KOIVG_FFI)
    target_compile_definitions(kuijs_deps INTERFACE KUIJS_NO_FFI)
  elseif (EMSCRIPTEN)
    # (CCallbacks are functions added to the table)
    target_link_options(kuijs_deps INTERFACE -sALLOW_TABLE_GROWTH)
  else()
    find_library(KOIVG_LIBFFI NAMES ffi)
    if (KOIVG_LIBFFI)
      target_link_libraries(kuijs_deps INTERFACE "${KOIVG_LIBFFI}")
    else()
      message(STATUS "kuijs: no libffi, its ffi module has typed adapters alone")
      target_compile_definitions(kuijs_deps INTERFACE KUIJS_FFI_ADAPTERS_ONLY)
    endif()
  endif()
  if (NOT WIN32 AND NOT EMSCRIPTEN)
    # (the ffi module finds the app's own functions with dlsym)
    target_link_options(kuijs_deps INTERFACE $<$<PLATFORM_ID:Darwin>:-Wl,-export_dynamic> $<$<PLATFORM_ID:Linux>:-rdynamic>)
  endif()
endif()
