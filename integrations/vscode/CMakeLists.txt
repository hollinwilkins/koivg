# The VS Code preview (koivg-preview): its webview's kuiapp, the wasm build's,
# copied into media/ as kuiapp's built (koivg-preview-media, part of the
# wasm presets' build), and the extension packaged (koivg-preview-vsix:
# koivg-preview-<version>.vsix here, by vsce through npx).

set(KOIVG_VSCODE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(KOIVG_VSCODE_MEDIA
  "${KOIVG_VSCODE_DIR}/media/kuiapp.js"
  "${KOIVG_VSCODE_DIR}/media/kuiapp.wasm"
  "${KOIVG_VSCODE_DIR}/media/kuiapp.data")

add_custom_command(
  OUTPUT ${KOIVG_VSCODE_MEDIA}
  COMMAND "${CMAKE_COMMAND}" -E copy_if_different
    "$<TARGET_FILE_DIR:kuiapp>/kuiapp.js"
    "$<TARGET_FILE_DIR:kuiapp>/kuiapp.wasm"
    "$<TARGET_FILE_DIR:kuiapp>/kuiapp.data"
    "${KOIVG_VSCODE_DIR}/media"
  # (copied again whenever kuiapp's linked again)
  COMMAND "${CMAKE_COMMAND}" -E touch ${KOIVG_VSCODE_MEDIA}
  DEPENDS kuiapp "$<TARGET_FILE:kuiapp>"
  COMMENT "koivg-preview: kuiapp into media/"
  VERBATIM)
add_custom_target(koivg-preview-media ALL DEPENDS ${KOIVG_VSCODE_MEDIA})

file(READ "${KOIVG_VSCODE_DIR}/package.json" KOIVG_VSCODE_PACKAGE)
string(JSON KOIVG_VSCODE_VERSION GET "${KOIVG_VSCODE_PACKAGE}" version)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${KOIVG_VSCODE_DIR}/package.json")
find_program(KOIVG_NPX npx)
if (KOIVG_NPX)
  add_custom_target(koivg-preview-vsix
    COMMAND "${KOIVG_NPX}" --yes @vscode/vsce package --no-dependencies
      --out "${KOIVG_VSCODE_DIR}/koivg-preview-${KOIVG_VSCODE_VERSION}.vsix"
    WORKING_DIRECTORY "${KOIVG_VSCODE_DIR}"
    DEPENDS koivg-preview-media
    COMMENT "koivg-preview: koivg-preview-${KOIVG_VSCODE_VERSION}.vsix"
    VERBATIM)
endif()
