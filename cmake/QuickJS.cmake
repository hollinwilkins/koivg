# quickjs-ng (dependencies/quickjs-ng) as a static library, and libffi, for
# kuijs.h: link kuijs_deps. KOIVG_FFI off (or no libffi): kuijs's ffi
# module left out (KUIJS_NO_FFI).
set(_qjs "${CMAKE_CURRENT_LIST_DIR}/../dependencies/quickjs-ng")
if (NOT TARGET quickjs)
  add_library(quickjs STATIC
    "${_qjs}/quickjs.c"
    "${_qjs}/dtoa.c"
    "${_qjs}/libregexp.c"
    "${_qjs}/libunicode.c")
  target_include_directories(quickjs SYSTEM PUBLIC "${_qjs}")
  target_compile_definitions(quickjs PRIVATE _GNU_SOURCE)
  if (NOT WIN32)
    target_link_libraries(quickjs PUBLIC m ${CMAKE_DL_LIBS})
  endif()
  find_package(Threads)
  if (Threads_FOUND)
    target_link_libraries(quickjs PUBLIC Threads::Threads)
  endif()
endif()

option(KOIVG_FFI "kuijs's ffi module (libffi)" ON)
if (NOT TARGET kuijs_deps)
  add_library(kuijs_deps INTERFACE)
  target_link_libraries(kuijs_deps INTERFACE quickjs)
  if (KOIVG_FFI)
    find_library(KOIVG_LIBFFI NAMES ffi)
    if (KOIVG_LIBFFI)
      target_link_libraries(kuijs_deps INTERFACE "${KOIVG_LIBFFI}")
    else()
      message(STATUS "kuijs: no libffi, its ffi module left out")
      target_compile_definitions(kuijs_deps INTERFACE KUIJS_NO_FFI)
    endif()
  else()
    target_compile_definitions(kuijs_deps INTERFACE KUIJS_NO_FFI)
  endif()
  if (NOT WIN32)
    # (the ffi module finds the app's own functions with dlsym)
    target_link_options(kuijs_deps INTERFACE $<$<PLATFORM_ID:Darwin>:-Wl,-export_dynamic> $<$<PLATFORM_ID:Linux>:-rdynamic>)
  endif()
endif()
