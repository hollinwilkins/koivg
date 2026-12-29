# koivg WYSIWYG editor for VS Code

Edit kuijs components (`.jsx`) on a canvas beside their code. The file stays
the source of truth: what you type shows on the canvas as you type, and
edits on the canvas become edits in the code, with VS Code's undo and saving
as usual.

## Install

```sh
cd integrations/vscode
npm run package        # media built, then koivg-editor-0.1.0.vsix
code --install-extension koivg-editor-0.1.0.vsix
```

## Try it from the source

```sh
cd integrations/vscode
npm run build-media     # kuiapp's wasm build (build-wasm) into media/
code --extensionDevelopmentPath="$PWD" ../../examples/apps
```

Open a `.jsx` file (`kanban.jsx`, for one) and run **koivg: Open WYSIWYG
Editor to the Side**, from the editor's title bar, the explorer's context
menu, or the command palette.

- **Click** something on the canvas: what made it is selected and outlined,
  and its code is selected beside it. Moving the cursor in the code selects
  on the canvas.
- **The inspector** shows the selection's text, attributes (a component's
  props) and style. Change a value and press Enter; an empty value removes
  it; the empty row at the bottom adds one. A value that's code stays code.
- **Insert and wrap**: put JSX before, inside or after the selection (it's
  indented like its neighbours), wrap the selection in a new element, or
  unwrap it.
- **Drag** the selection to move it among its siblings or into another
  element. Where it will go shows as you drag.
- **Edit component**: on a component's call site (`<Card .../>`), open the
  component's own file at its element, with the page still running it.
- **Conditions**: `{cond && <X/>}` and `{cond ? <X/> : <Y/>}` can be forced
  to Show or Hide in the editor (the file isn't changed), so you can design
  what they show when they're off.
- **Keys**, with no field focused: Delete removes, Alt+Up and Alt+Down move
  among siblings, Cmd/Ctrl+Z undoes the canvas's edits (Shift redoes), and
  Escape selects nothing. Double-click goes to the text.
- **Imports**: files beside the document (`.jsx`, `.js`, `.json`) are given
  to the canvas; when one changes on disk, it runs again. `name.json` beside
  `name.jsx` is its data (`useData()`).
- `koivg.backend` picks the renderer: `webgpu` (the default; WebGL where
  the webview has no WebGPU), `webgl` or `cpu`. It applies to editors opened
  after it changes. The one in use is in the koivg output channel.

## How it works

- `extension.js`: a custom editor (`koivg.jsx`) whose webview runs kuiapp's
  editor (`kuiapp --edit --host`, the wasm build).
- `protocol.js`: byte ↔ UTF-16 offsets, the one edit between two texts, and
  the files given.
- `media/main.js`: the webview. It puts the files in the wasm file system
  (kuiapp takes them in as saved files) and passes messages both ways.

| Extension → webview | Webview → extension |
|---|---|
| `init` (files, document, data, backend) | `ready`, `running` |
| `file` (a file's text: the document's as it's typed) | `edit` (the document's whole new text) |
| `cursor` (the code's cursor, a byte offset) | `select` (a byte range) |
| | `state` (its revision, and its error), `log` |

## Tests

```sh
npm test               # protocol.js
sh test/vscode.sh      # the extension in VS Code (a window of its own)
EXTENSION=dir sh test/vscode.sh   # a packaged one (the .vsix unzipped: dir/extension)
```

`test/webview.html` runs the webview in a browser, standing in for VS Code
(serve koivg's root and open `/integrations/vscode/test/webview.html`).
