// The webview: kuiapp (its wasm build) started once the extension's sent the
// files, koivg made once for every app it shows; the extension's messages
// after that (a file's text: the document's own as it's typed) put into its
// file system, where kuiapp takes them in (the app loaded again), and
// another app opened in the same kuiapp; what it prints sent on.
'use strict';

(function () {
  const vscode = acquireVsCodeApi();
  const status = document.getElementById('status');
  let started = false, starting = false;

  function write(path, text) {
    const FS = window.Module.FS;
    const dir = path.slice(0, path.lastIndexOf('/'));
    if (dir) FS.mkdirTree(dir);
    FS.writeFile(path, text);
  }

  // the renderer asked for (webgpu, webgl or cpu), as kuiapp names it:
  // WebGPU only where the webview has an adapter for it, else WebGL
  async function backendFor(asked) {
    if (asked === 'cpu') return 'cpu';
    if (asked === 'webgl') return 'gl';
    let adapter = null;
    try { adapter = navigator.gpu ? await navigator.gpu.requestAdapter() : null; } catch { adapter = null; }
    if (adapter) return 'webgpu';
    vscode.postMessage({ type: 'log', text: "koivg: WebGPU isn't available here: WebGL" });
    return 'gl';
  }

  async function start(init) {
    const backend = await backendFor(init.backend || 'webgpu');
    const args = [init.doc, '--backend', backend];
    if (init.data) args.push('--data', init.data);
    window.Module = {
      arguments: args,
      canvas: document.getElementById('canvas'),
      locateFile: (file) => init.base + '/' + file,
      print: (t) => vscode.postMessage({ type: 'log', text: t }),
      printErr: (t) => { vscode.postMessage({ type: 'error', text: t }); status.textContent = t; },
      setStatus: (t) => { status.textContent = t; },
      preRun: [() => { for (const f of init.files) write(f.path, f.text); }],
      onRuntimeInitialized: () => {
        status.textContent = '';
        started = true;
        vscode.postMessage({ type: 'running' });
      },
    };
    const script = document.createElement('script');
    script.src = init.base + '/kuiapp.js';
    script.onerror = () => { status.textContent = 'kuiapp.js is missing: run npm run build-media in integrations/vscode'; };
    document.body.appendChild(script);
  }

  window.addEventListener('message', (event) => {
    const m = event.data;
    if (m.type === 'init' && !started && !starting) {
      starting = true;
      start(m);
    }
    else if (!started) return;
    else if (m.type === 'file') { status.textContent = ''; write(m.path, m.text); }
    else if (m.type === 'open') {
      // (its files first: the app runs on the next frame)
      status.textContent = '';
      for (const f of m.files) write(f.path, f.text);
      window.Module.ccall('kuiapp_open', null, ['string', 'string'], [m.doc, m.data || '']);
    }
  });
  window.onerror = (message) => { status.textContent = String(message); };
  vscode.postMessage({ type: 'ready' });
})();
