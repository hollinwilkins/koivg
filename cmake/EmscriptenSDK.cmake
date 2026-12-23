# A toolchain file (from scriblz): emsdk cloned into <build>/.emsdk, its
# KOIVG_EMSDK_VERSION installed and activated, then Emscripten's toolchain.
# (Also read in try_compile's projects: the first configure's dir kept.)
if (NOT DEFINED KOIVG_EMSDK_VERSION)
  # (koicc's: the emdawnwebgpu its koi.h is written for)
  set(KOIVG_EMSDK_VERSION "7.0.4" CACHE STRING "EMSDK version")
endif()
if (NOT DEFINED KOIVG_EMSDK_DIR)
  set(KOIVG_EMSDK_DIR "${CMAKE_BINARY_DIR}/.emsdk" CACHE PATH "Where emsdk is installed")
endif()
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES KOIVG_EMSDK_VERSION KOIVG_EMSDK_DIR)

set(EMSDK_DIR "${KOIVG_EMSDK_DIR}")

if (WIN32)
  set(_emsdk "${EMSDK_DIR}/emsdk.bat")
else()
  set(_emsdk "${EMSDK_DIR}/emsdk")
endif()

set(_emsdk_root "${EMSDK_DIR}/upstream/emscripten")

if (NOT EXISTS "${_emsdk}")
  find_package(Git REQUIRED QUIET)
  message(STATUS "[emsdk] Cloning emsdk into ${EMSDK_DIR}")
  execute_process(
      COMMAND ${GIT_EXECUTABLE} clone --depth 1
          https://github.com/emscripten-core/emsdk.git
          "${EMSDK_DIR}"
      RESULT_VARIABLE _emsdk_clone_result
  )
  if(NOT _emsdk_clone_result EQUAL 0)
    message(FATAL_ERROR "[emsdk] git clone failed")
  endif()
endif()

set(_emsdk_current_version_file "${EMSDK_DIR}/.current_version")
set(_emsdk_current_version "")

if (EXISTS "${_emsdk_current_version_file}")
  file(READ "${_emsdk_current_version_file}" _emsdk_current_version)
endif()

if (NOT _emsdk_current_version STREQUAL KOIVG_EMSDK_VERSION)
  message(STATUS "[emsdk] Installing emsdk version ${KOIVG_EMSDK_VERSION}")
  execute_process(
    COMMAND "${_emsdk}" install ${KOIVG_EMSDK_VERSION}
    WORKING_DIRECTORY "${EMSDK_DIR}"
    RESULT_VARIABLE _emsdk_install_result
  )

  if (NOT _emsdk_install_result EQUAL 0)
    message(FATAL_ERROR "[emsdk] Failed to install version ${KOIVG_EMSDK_VERSION}")
  endif()

  execute_process(
    COMMAND "${_emsdk}" activate ${KOIVG_EMSDK_VERSION} --embedded
    WORKING_DIRECTORY "${EMSDK_DIR}"
    RESULT_VARIABLE _emsdk_activate_result
  )
  if (NOT _emsdk_activate_result EQUAL 0)
    message(FATAL_ERROR "[emsdk] Failed to activate emscripten ${KOIVG_EMSDK_VERSION}")
  endif()

  file (WRITE "${_emsdk_current_version_file}" "${KOIVG_EMSDK_VERSION}")
endif()

set(EMSCRIPTEN_ROOT_PATH "${_emsdk_root}")
include("${_emsdk_root}/cmake/Modules/Platform/Emscripten.cmake")
