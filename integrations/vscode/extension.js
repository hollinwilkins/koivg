// The koivg preview in VS Code: one panel beside the code running kuiapp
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
  context.subscriptions.push(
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
  // (for tests: the preview, its state)
  return { preview };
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
