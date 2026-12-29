# koivg preview for VS Code

A live preview of kuijs apps (`.jsx`) beside their code. The app runs as you
type (saved or not), and again when a file it imports changes on disk. It's
one panel, following the active `.jsx` editor: koivg starts once, and
another app opens in it in a few milliseconds.

## Install

```sh
cmake --preset wasm
cmake --build build-wasm --target koivg-preview-vsix   # koivg-preview-0.1.0.vsix here
code --install-extension integrations/vscode/koivg-preview-0.1.0.vsix
```

`npm run package` (in `integrations/vscode`) does the same. The wasm build
(`cmake --build build-wasm`) copies kuiapp into `media/` as it's built
(`koivg-preview-media`); packaging needs `npx` (vsce).

## Try it from the source

```sh
cd integrations/vscode
npm run build-media     # cmake's koivg-preview-media: kuiapp's wasm build into media/
code --extensionDevelopmentPath="$PWD" ../../examples/apps
```

Open a `.jsx` file (`kanban.jsx`, for one) and run **koivg: Open Preview to
the Side**, from the editor's title bar, the explorer's context menu, or the
command palette.

- **Following**: the preview shows the active `.jsx` editor's app. **koivg:
  Toggle Preview Lock** keeps it on its app.
- **Imports**: files beside the document (`.jsx`, `.js`, `.json`) are given
  to the preview; when one changes on disk, the app runs again. `name.json`
  beside `name.jsx` is its data (`useData()`).
- **Errors** (a parse error as you type, a throw) go to the koivg output
  channel; the app runs again once it's fixed.
- `koivg.backend` picks the renderer: `webgpu` (the default; WebGL where
  the webview has no WebGPU), `webgl` or `cpu`. Changed, the preview starts
  again with it. The one in use is in the koivg output channel.
- A hidden preview draws nothing (the webview gets no frames); shown again,
  it catches up.

## The layout editor

A `.kui.jsx` layout file opens in the koivg Layout Editor with **Open
With... → koivg Layout Editor** (the text editor stays the default). It's
the layout editor (`tools/layout-editor`, packed in kuiapp's wasm build) in
a webview, on the document's text:

- VS Code's changes (typed, or from another editor) are taken in: the
  layout editor opens the file again.
- The layout editor's changes are the document's, as edits: VS Code's undo
  and save work on them, and the file is written as VS Code saves it.
- `name.host.json` beside it (the layout editor's host samples) and
  `name.editor.json` (its preview sizes) are written to disk as the editor
  changes them.

## How it works

- `extension.js`: the preview panel, a webview running kuiapp (the wasm
  build), started once; another app opened with `kuiapp_open` (kuiapp
  closes the last app's kui and kuijs and keeps koivg).
- `protocol.js`: the files given (those beside the document) and their paths
  in the wasm file system.
- `media/main.js`: the webview. It puts the files in the wasm file system;
  kuiapp watches the app's files and runs it again when one changes.

| Extension → webview | Webview → extension |
|---|---|
| `init` (files, document, data, backend) | `ready`, `running` |
| `file` (a file's text: the document's as it's typed) | `log`, `error` (kuiapp's output: `kuiapp: watching <path>` once an app's loaded) |
| `open` (another app: its files, document, data) | |

## Tests

```sh
npm test               # protocol.js
sh test/vscode.sh      # the extension in VS Code (a window of its own)
EXTENSION=dir sh test/vscode.sh   # a packaged one (the .vsix unzipped: dir/extension)
```

`test/webview.html` runs the webview in a browser, standing in for VS Code
(serve koivg's root and open `/integrations/vscode/test/webview.html`;
`?backend=webgl` or `?backend=cpu` for the other renderers, which the VS
Code test leaves to it).
