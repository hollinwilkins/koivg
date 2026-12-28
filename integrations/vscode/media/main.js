// The webview: kuiapp's editor (its wasm build, in --edit --host) started
// once the extension's sent the files; the extension's messages after that
// (a file's text: the document's own as it's typed) put into its file system,
// where its editor takes them in; what it posts (edits, selections, its
// state) sent on.
'use strict';

(function () {
  const vscode = acquireVsCodeApi();
  const status = document.getElementById('status');
  let started = false;

  function write(path, text) {
    const FS = window.Module.FS;
    const dir = path.slice(0, path.lastIndexOf('/'));
    if (dir) FS.mkdirTree(dir);
    FS.writeFile(path, text);
  }

  function start(init) {
    let backend = init.backend;
    if (backend === 'auto' || !backend) backend = navigator.gpu ? 'webgpu' : 'gl';
    const args = [init.doc, '--edit', '--host', '--backend', backend];
    if (init.data) args.push('--data', init.data);
    window.Module = {
      arguments: args,
      canvas: document.getElementById('canvas'),
      locateFile: (file) => init.base + '/' + file,
      print: (t) => vscode.postMessage({ type: 'log', text: t }),
      printErr: (t) => { vscode.postMessage({ type: 'log', text: t }); status.textContent = t; },
      setStatus: (t) => { status.textContent = t; },
      preRun: [() => { for (const f of init.files) write(f.path, f.text); }],
      onRuntimeInitialized: () => {
        status.textContent = '';
        started = true;
        vscode.postMessage({ type: 'running' });
      },
      kuiHost: {
        cursor: -1,
        post: (kind, text) => vscode.postMessage({ type: kind, text }),
      },
    };
    const script = document.createElement('script');
    script.src = init.base + '/kuiapp.js';
    script.onerror = () => { status.textContent = 'kuiapp.js is missing: run npm run build-media in integrations/vscode'; };
    document.body.appendChild(script);
  }

  window.addEventListener('message', (event) => {
    const m = event.data;
    if (m.type === 'init' && !started && !window.Module) start(m);
    else if (!started) return;
    else if (m.type === 'file') write(m.path, m.text);
    else if (m.type === 'cursor') window.Module.kuiHost.cursor = m.offset;
  });
  window.onerror = (message) => { status.textContent = String(message); };
  vscode.postMessage({ type: 'ready' });
})();
