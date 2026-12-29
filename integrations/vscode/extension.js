// The koivg preview in VS Code, and the layout editor for .kui.jsx files.
// The preview: one panel beside the code running kuiapp
// (its wasm build) in a webview, koivg started once for every app it shows.
// It follows the active .jsx editor (unless locked to its app): another
// app's opened in the same kuiapp, not a new one. VS Code's text is the
// source: each change to it goes to the preview as it's typed (saved or
// not), and files beside it changed on disk too; the app runs again on each.
'use strict';

const vscode = require('vscode');
const fs = require('fs');
const path = require('path');
const { sourceFiles, webPath } = require('./protocol');

let log;

const isApp = (document) => document && document.uri.scheme === 'file' && /\.jsx$/.test(document.uri.fsPath);

function activate(context) {
  log = vscode.window.createOutputChannel('koivg');
  const preview = new Preview(context);
  const layouts = new LayoutEditors(context);
  context.subscriptions.push(
    vscode.window.registerCustomEditorProvider('koivg.layoutEditor', layouts, { webviewOptions: { retainContextWhenHidden: true } }),
    log,
    { dispose: () => preview.close() },
    vscode.commands.registerCommand('koivg.openToSide', async (uri) => {
      const document = uri ? await vscode.workspace.openTextDocument(uri) : vscode.window.activeTextEditor && vscode.window.activeTextEditor.document;
      if (isApp(document)) preview.show(document, true);
    }),
    vscode.commands.registerCommand('koivg.toggleLock', () => preview.lock(!preview.locked)),
    vscode.window.onDidChangeActiveTextEditor((editor) => {
      if (preview.panel && !preview.locked && editor && isApp(editor.document)) preview.show(editor.document, false);
    }),
    vscode.workspace.onDidChangeConfiguration((e) => {
      if (e.affectsConfiguration('koivg.backend')) preview.restart();
    }),
  );
  // (for tests: the preview, its state; the layout editors open)
  return { preview, layouts };
}

function deactivate() {}

class Preview {
  constructor(context) {
    this.media = vscode.Uri.joinPath(context.extensionUri, 'media');
    this.panel = null;
    this.document = null;
    this.locked = false;
    this.reset();
  }

  // (as a new page: nothing run, nothing given)
  reset() {
    // running; the app watched (kuiapp takes in its changes from then on:
    // its webview path); the app's loads since it opened (each change taken
    // in); its last error (cleared by a load); the renderer it started, and
    // its starts (koivg made: one a page)
    this.state = { running: false, watching: null, reloads: 0, error: null, backend: null, starts: 0 };
    // (the files given: their text, by path)
    this.sent = new Map();
  }

  // the panel beside the code, showing document's app (opened in the
  // running kuiapp, or kuiapp started for it)
  show(document, reveal) {
    const changed = document !== this.document;
    this.document = document;
    this.typed = false;
    if (!this.panel) this.create();
    else if (reveal) this.panel.reveal(vscode.ViewColumn.Beside, true);
    this.title();
    this.watch(path.dirname(document.uri.fsPath));
    if (changed && this.state.running) this.open();
  }

  lock(locked) {
    this.locked = locked;
    if (this.panel) this.title();
  }

  title() {
    this.panel.title = 'Preview ' + path.basename(this.document.uri.fsPath) + (this.locked ? ' (locked)' : '');
  }

  create() {
    this.panel = vscode.window.createWebviewPanel('koivg.preview', 'Preview', { viewColumn: vscode.ViewColumn.Beside, preserveFocus: true }, {
      enableScripts: true,
      retainContextWhenHidden: true,
      localResourceRoots: [this.media],
    });
    this.panel.webview.html = html(this.panel.webview, this.media);
    this.disposables = [
      this.panel.webview.onDidReceiveMessage((m) => this.received(m)),
      vscode.workspace.onDidChangeTextDocument((e) => {
        if (e.document === this.document && e.contentChanges.length > 0) this.typed = true, this.sendText();
      }),
    ];
    this.panel.onDidDispose(() => this.close(true));
  }

  // (the page again, koivg started again: another renderer)
  restart() {
    if (!this.panel) return;
    this.reset();
    this.panel.webview.html = html(this.panel.webview, this.media) + `<!-- ${Date.now()} -->`;
  }

  close(disposed) {
    clearTimeout(this.timer);
    for (const d of this.disposables || []) d.dispose();
    if (this.watcher) this.watcher.dispose();
    this.disposables = [], this.watcher = null, this.folder = null;
    if (!disposed && this.panel) this.panel.dispose();
    this.panel = null, this.document = null, this.locked = false;
    this.reset();
  }

  // files in dir changed on disk (not the document: its text is VS Code's)
  watch(dir) {
    if (dir === this.folder) return;
    if (this.watcher) this.watcher.dispose();
    this.folder = dir;
    this.watcher = vscode.workspace.createFileSystemWatcher(new vscode.RelativePattern(dir, '**/*.{jsx,js,json}'));
    const changed = (uri) => {
      // (as sourceFiles: not in dot folders or node_modules)
      const rel = path.relative(dir, uri.fsPath).split(path.sep);
      if (uri.fsPath === this.document.uri.fsPath || rel.some((p) => p.startsWith('.') || p === 'node_modules')) return;
      fs.readFile(uri.fsPath, 'utf8', (err, text) => { if (!err) this.give(uri.fsPath, text); });
    };
    this.watcher.onDidChange(changed);
    this.watcher.onDidCreate(changed);
  }

  post(message) {
    if (this.panel && (this.state.running || message.type === 'init')) this.panel.webview.postMessage(message);
  }

  // (a file to the page, if it hasn't its text; before it runs, init's
  // files have it)
  give(file, text) {
    const p = webPath(file);
    if (!this.state.running || this.sent.get(p) === text) return;
    this.sent.set(p, text);
    this.post({ type: 'file', path: p, text });
  }

  // (the document's text to the preview, a beat after the last keystroke)
  sendText() {
    clearTimeout(this.timer);
    const document = this.document;
    this.timer = setTimeout(() => { if (document === this.document) this.give(document.uri.fsPath, document.getText()); }, 60);
  }

  // the document's files the page hasn't (those beside it, and its own
  // text), its webview path and its data's (name.json beside it, as
  // kuiapp's)
  files() {
    const file = this.document.uri.fsPath;
    const files = [];
    const add = (f, text) => {
      const p = webPath(f);
      if (this.sent.get(p) !== text) this.sent.set(p, text), files.push({ path: p, text });
    };
    for (const f of sourceFiles(path.dirname(file))) {
      if (f === file) continue;
      try { add(f, fs.readFileSync(f, 'utf8')); } catch { /* gone since */ }
    }
    add(file, this.document.getText());
    const json = file.replace(/\.jsx$/, '.json');
    this.opened = webPath(file);
    return { doc: webPath(file), files, data: fs.existsSync(json) ? webPath(json) : null };
  }

  init() {
    const backend = vscode.workspace.getConfiguration('koivg').get('backend', 'webgpu');
    this.post({ type: 'init', base: this.panel.webview.asWebviewUri(this.media).toString(), backend, ...this.files() });
  }

  // (another app in the running kuiapp)
  open() {
    this.state.watching = null, this.state.reloads = 0, this.state.error = null;
    this.post({ type: 'open', ...this.files() });
  }

  received(m) {
    switch (m.type) {
      case 'ready':
        this.init();
        break;
      case 'running':
        this.state.running = true;
        // (another document shown while it started)
        if (this.opened !== webPath(this.document.uri.fsPath)) this.open();
        break;
      case 'log': {
        // (kuiapp names the renderer it started, tells each load again, and
        // the app it watches)
        const started = /^kuiapp: (webgpu|gl|cpu)$/.exec(m.text);
        if (started) this.state.backend = started[1] === 'gl' ? 'webgl' : started[1], this.state.starts++;
        if (m.text === 'kuiapp: reloaded') this.state.reloads++, this.state.error = null;
        const watching = /^kuiapp: watching (.*)$/.exec(m.text);
        if (watching) {
          this.state.watching = watching[1];
          // (typed before it watched: sent again, taken in now)
          if (this.typed && watching[1] === webPath(this.document.uri.fsPath)) this.sent.delete(watching[1]), this.sendText();
          break;
        }
        log.appendLine(started ? 'koivg: rendering with ' + this.state.backend : m.text);
        break;
      }
      case 'error':
        this.state.error = m.text;
        log.appendLine(m.text);
        break;
    }
  }
}

// The layout editor (tools/layout-editor, packed in kuiapp's wasm build) on
// a .kui.jsx document: a custom text editor. The document's text is the
// editor's file in the webview's file system: VS Code's changes written
// there (the editor opens it again), the editor's (it writes the file as it
// edits) sent back and made the document's (an edit, so undo and save are
// VS Code's). Its host.json beside it written to disk as the editor writes
// it.
class LayoutEditors {
  constructor(context) {
    this.media = vscode.Uri.joinPath(context.extensionUri, 'media');
    // (each open: its document's path, and its state, for tests)
    this.open = new Map();
  }

  resolveCustomTextEditor(document, panel) {
    const file = document.uri.fsPath;
    const web = webPath(file);
    const hostFile = file.replace(/\.kui\.jsx$/, '') + '.host.json';
    const hostWeb = webPath(hostFile);
    // (the editor's own settings beside it: its preview sizes)
    const editorFile = file.replace(/\.kui\.jsx$/, '') + '.editor.json';
    const editorWeb = webPath(editorFile);
    const state = { running: false, opened: 0, reloads: 0, saves: 0, error: null, edits: 0 };
    this.open.set(file, state);
    let applying = false;
    panel.webview.options = { enableScripts: true, localResourceRoots: [this.media] };
    panel.webview.html = html(panel.webview, this.media);
    const settings = '/kuilayout/' + path.basename(file) + '.json';
    const subscriptions = [
      panel.webview.onDidReceiveMessage(async (m) => {
        if (m.type === 'ready') {
          const files = [{ path: web, text: document.getText() }];
          try { files.push({ path: hostWeb, text: fs.readFileSync(hostFile, 'utf8') }); } catch { /* none */ }
          try { files.push({ path: editorWeb, text: fs.readFileSync(editorFile, 'utf8') }); } catch { /* none */ }
          files.push({ path: settings, text: JSON.stringify({ file: web, autosave: true, watch: true }) });
          const backend = vscode.workspace.getConfiguration('koivg').get('backend', 'webgpu');
          panel.webview.postMessage({
            type: 'init', base: panel.webview.asWebviewUri(this.media).toString(), backend,
            doc: '/tools/layout-editor/editor.jsx', data: settings, files, syncBack: [web, hostWeb, editorWeb],
          });
        } else if (m.type === 'running') state.running = true;
        else if (m.type === 'log') {
          if (m.text.startsWith('kuilayout: opened')) state.opened++;
          if (m.text.startsWith('kuilayout: reloaded')) state.reloads++;
          if (m.text.startsWith('kuilayout: saved')) state.saves++;
        } else if (m.type === 'error') {
          state.error = m.text;
          if (log) log.appendLine(m.text);
        } else if (m.type === 'edited') {
          if (m.path === hostWeb) fs.writeFile(hostFile, m.text, () => {});
          else if (m.path === editorWeb) fs.writeFile(editorFile, m.text, () => {});
          else if (m.path === web && m.text !== document.getText()) {
            // (the editor's change: the document's, as one edit)
            const all = new vscode.Range(document.positionAt(0), document.positionAt(document.getText().length));
            const edit = new vscode.WorkspaceEdit();
            edit.replace(document.uri, all, m.text);
            applying = true;
            try { await vscode.workspace.applyEdit(edit); } finally { applying = false; }
            state.edits++;
          }
        }
      }),
      vscode.workspace.onDidChangeTextDocument((e) => {
        if (e.document !== document || applying || e.contentChanges.length === 0) return;
        panel.webview.postMessage({ type: 'file', path: web, text: document.getText() });
      }),
    ];
    panel.onDidDispose(() => {
      for (const d of subscriptions) d.dispose();
      this.open.delete(file);
    });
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
