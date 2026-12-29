// The koivg WYSIWYG editor in VS Code: a custom editor for .jsx, opened
// beside the text editor, running kuiapp's editor (its wasm build) in a
// webview. VS Code's text is the source of truth: each change to it goes to
// the canvas as it's typed, and the canvas's edits come back as edits to it
// (VS Code's undo and saving as ever). A click on the canvas selects its code
// (revealed beside it); the code's cursor selects what it's in.
'use strict';

const vscode = require('vscode');
const fs = require('fs');
const path = require('path');
const { byteOffset, charIndex, diff, sourceFiles, webPath, fsPath } = require('./protocol');

// components' files opened from a page (Edit component): each's page, run
// while it's edited, and where its element is
const components = new Map();

let log;

function activate(context) {
  log = vscode.window.createOutputChannel('koivg');
  const provider = new Provider(context);
  context.subscriptions.push(
    log,
    vscode.window.registerCustomEditorProvider('koivg.jsx', provider, {
      webviewOptions: { retainContextWhenHidden: true },
      supportsMultipleEditorsPerDocument: true,
    }),
    vscode.commands.registerCommand('koivg.openToSide', async (uri) => {
      uri = uri || (vscode.window.activeTextEditor && vscode.window.activeTextEditor.document.uri);
      if (!uri) return;
      await vscode.commands.executeCommand('vscode.openWith', uri, 'koivg.jsx', vscode.ViewColumn.Beside);
    }),
  );
  // (for tests: the open editors' states)
  return { editors: provider.editors };
}

function deactivate() {}

class Provider {
  constructor(context) {
    this.context = context;
    this.editors = new Set();
  }

  resolveCustomTextEditor(document, panel) {
    const editor = new Editor(this.context, document, panel);
    this.editors.add(editor);
    panel.onDidDispose(() => {
      editor.dispose();
      this.editors.delete(editor);
    });
  }
}

class Editor {
  constructor(context, document, panel) {
    this.document = document;
    this.panel = panel;
    this.state = { ready: false, rev: null, error: null, edits: 0, selects: 0, backend: null };
    this.disposables = [];
    // (a selection this editor set in the code: not sent back)
    this.revealing = null;
    const media = vscode.Uri.joinPath(context.extensionUri, 'media');
    panel.webview.options = { enableScripts: true, localResourceRoots: [media] };
    panel.webview.html = html(panel.webview, media);
    this.media = panel.webview.asWebviewUri(media).toString();

    this.disposables.push(
      panel.webview.onDidReceiveMessage((m) => this.received(m)),
      vscode.workspace.onDidChangeTextDocument((e) => {
        if (e.document === document && e.contentChanges.length > 0) this.sendText();
      }),
      vscode.window.onDidChangeTextEditorSelection((e) => {
        if (e.textEditor.document !== document) return;
        const s = e.selections[0];
        if (this.revealing !== null && s.isEqual(this.revealing)) return;
        this.revealing = null;
        const text = document.getText();
        this.post({ type: 'cursor', offset: byteOffset(text, document.offsetAt(s.active)) });
      }),
    );
    // files beside it changed on disk (not this one: its text is VS Code's)
    const dir = path.dirname(document.uri.fsPath);
    const watcher = vscode.workspace.createFileSystemWatcher(new vscode.RelativePattern(dir, '**/*.{jsx,js,json}'));
    const changed = (uri) => {
      if (uri.fsPath === document.uri.fsPath) return;
      fs.readFile(uri.fsPath, 'utf8', (err, text) => { if (!err) this.post({ type: 'file', path: webPath(uri.fsPath), text }); });
    };
    watcher.onDidChange(changed);
    watcher.onDidCreate(changed);
    this.disposables.push(watcher);
  }

  post(message) {
    if (this.state.ready || message.type === 'init') this.panel.webview.postMessage(message);
  }

  // (the document's text to the canvas, a beat after the last keystroke)
  sendText() {
    clearTimeout(this.timer);
    this.timer = setTimeout(() => this.post({ type: 'file', path: webPath(this.document.uri.fsPath), text: this.document.getText() }), 60);
  }

  init() {
    const file = this.document.uri.fsPath;
    // (a component's file: its page runs, the page's files given too)
    const component = components.get(file);
    const entry = component ? component.entry : null;
    const dirs = [...new Set([path.dirname(file), ...(entry ? [path.dirname(entry)] : [])])];
    const files = [...new Set(dirs.flatMap((d) => sourceFiles(d)))]
      .filter((f) => f !== file)
      .map((f) => { try { return { path: webPath(f), text: fs.readFileSync(f, 'utf8') }; } catch { return null; } })
      .filter((f) => f !== null);
    files.push({ path: webPath(file), text: this.document.getText() });
    // (its data: name.json beside it, as kuiapp's; its page's)
    const json = (entry || file).replace(/\.jsx$/, '.json');
    const backend = vscode.workspace.getConfiguration('koivg').get('backend', 'webgpu');
    this.post({
      type: 'init', base: this.media, doc: webPath(file), files, backend,
      data: fs.existsSync(json) ? webPath(json) : null,
      entry: entry ? webPath(entry) : null,
    });
  }

  async received(m) {
    switch (m.type) {
      case 'ready':
        this.init();
        break;
      case 'running': {
        this.state.ready = true;
        // (a component's file: its element selected)
        const component = components.get(this.document.uri.fsPath);
        if (component) this.post({ type: 'cursor', offset: component.offset });
        break;
      }
      case 'open': {
        // Edit component: its file, at its element, the page running it
        const [offset, file, entry] = m.text.split('\t');
        await this.openComponent(fsPath(file), Number(offset), fsPath(entry));
        break;
      }
      case 'edit':
        await this.applyEdit(m.text);
        break;
      case 'select':
        this.reveal(m.text);
        break;
      case 'state': {
        // (its revision, then its error or nothing)
        const space = m.text.indexOf(' ');
        this.state.rev = Number(m.text.slice(0, space));
        this.state.error = m.text.slice(space + 1) || null;
        if (this.state.error) log.appendLine(this.state.error);
        break;
      }
      case 'log': {
        // (kuiapp names the renderer it started: the one it uses)
        const started = /^kuiapp: (webgpu|gl|cpu)$/.exec(m.text);
        if (started) this.state.backend = started[1] === 'gl' ? 'webgl' : started[1];
        log.appendLine(started ? 'koivg: rendering with ' + this.state.backend : m.text);
        break;
      }
    }
  }

  // the canvas's edit (its whole text): the one change to VS Code's
  async applyEdit(text) {
    const d = diff(this.document.getText(), text);
    if (d === null) return;
    const edit = new vscode.WorkspaceEdit();
    edit.replace(this.document.uri, new vscode.Range(this.document.positionAt(d.start), this.document.positionAt(d.end)), d.text);
    this.state.edits++;
    await vscode.workspace.applyEdit(edit);
  }

  async openComponent(file, offset, entry) {
    components.set(file, { entry, offset });
    const doc = await vscode.workspace.openTextDocument(file);
    const at = doc.positionAt(charIndex(doc.getText(), offset));
    await vscode.window.showTextDocument(doc, { viewColumn: vscode.ViewColumn.One, selection: new vscode.Selection(at, at), preserveFocus: true });
    await vscode.commands.executeCommand('vscode.openWith', doc.uri, 'koivg.jsx', vscode.ViewColumn.Beside);
  }

  // a canvas selection (its byte range): selected and shown in the code
  async reveal(range) {
    const [s, e] = range.split(' ').map(Number);
    const text = this.document.getText();
    const sel = new vscode.Selection(this.document.positionAt(charIndex(text, s)), this.document.positionAt(charIndex(text, e)));
    this.state.selects++;
    this.revealing = sel;
    let shown = vscode.window.visibleTextEditors.find((t) => t.document === this.document);
    if (!shown) shown = await vscode.window.showTextDocument(this.document, { viewColumn: vscode.ViewColumn.One, preserveFocus: true });
    shown.selection = sel;
    shown.revealRange(sel, vscode.TextEditorRevealType.InCenterIfOutsideViewport);
  }

  dispose() {
    clearTimeout(this.timer);
    for (const d of this.disposables) d.dispose();
  }
}

function html(webview, media) {
  const src = webview.cspSource;
  const main = webview.asWebviewUri(vscode.Uri.joinPath(media, 'main.js'));
  return `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src ${src} blob: data:; style-src 'unsafe-inline'; script-src ${src} 'wasm-unsafe-eval'; connect-src ${src}; worker-src blob:;">
<style>
  html, body { margin: 0; padding: 0; overflow: hidden; background: #ffffff; }
  #canvas-container { width: 100vw; height: 100vh; }
  #canvas { display: block; }
  #canvas:focus { outline: none; }
  #status { position: fixed; left: 12px; bottom: 8px; font: 12px system-ui, sans-serif; color: #5b6270; }
</style>
</head>
<body>
<div id="canvas-container"><canvas id="canvas" tabindex="-1"></canvas></div>
<div id="status">Starting…</div>
<script src="${main}"></script>
</body>
</html>`;
}

module.exports = { activate, deactivate };
