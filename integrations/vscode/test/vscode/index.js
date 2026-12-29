// The extension in VS Code (code --extensionTestsPath): a copy of kanban
// opened, its editor beside it; the webview's run told back (its state),
// a change typed taken in, the canvas's edit and selection made in the code.
'use strict';

const vscode = require('vscode');
const assert = require('node:assert');
const path = require('path');

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function until(what, test, ms = 30000) {
  const end = Date.now() + ms;
  while (Date.now() < end) {
    const v = test();
    if (v) return v;
    await sleep(100);
  }
  throw new Error('timed out: ' + what);
}

async function run() {
  const folder = vscode.workspace.workspaceFolders[0].uri.fsPath;
  const uri = vscode.Uri.file(path.join(folder, 'kanban.jsx'));
  const ext = vscode.extensions.all.find((e) => e.packageJSON.name === 'koivg-editor');
  const doc = await vscode.workspace.openTextDocument(uri);
  await vscode.window.showTextDocument(doc, vscode.ViewColumn.One);
  const api = await ext.activate();
  // (the editor opened beside it again, with backend set: its first run,
  // no error, and the renderer it started)
  const open = async (backend) => {
    await vscode.workspace.getConfiguration('koivg').update('backend', backend, vscode.ConfigurationTarget.Global);
    for (const e of [...api.editors]) e.panel.dispose();
    await vscode.commands.executeCommand('koivg.openToSide', uri);
    const editor = await until('the editor', () => [...api.editors][0]);
    await until('its first run with ' + backend, () => editor.state.rev !== null && editor.state.backend !== null, 60000);
    assert.strictEqual(editor.state.error, null);
    console.log('koivg: asked for', backend + ', rendering with', editor.state.backend);
    return editor;
  };
  const gpu = await open('webgpu');
  const webgpu = gpu.state.backend;
  assert.ok(webgpu === 'webgpu' || webgpu === 'webgl');
  assert.strictEqual((await open('webgl')).state.backend, 'webgl');
  assert.strictEqual((await open('cpu')).state.backend, 'cpu');
  const editor = await open('webgpu');
  assert.strictEqual(editor.state.backend, webgpu);
  const first = editor.state.rev;
  console.log('koivg: running, revision', first);

  // typed in the code: taken in
  const at = doc.getText().indexOf('gap: 4 }');
  const typed = new vscode.WorkspaceEdit();
  typed.replace(uri, new vscode.Range(doc.positionAt(at + 5), doc.positionAt(at + 6)), '12');
  await vscode.workspace.applyEdit(typed);
  await until('the change taken in', () => editor.state.rev > first);
  assert.strictEqual(editor.state.error, null);
  console.log('koivg: a typed change taken in, revision', editor.state.rev);

  // the canvas's edit (as the webview posts it): one edit to the code
  const before = doc.getText();
  await editor.received({ type: 'edit', text: before.replace('gap: 12 }', 'gap: 20 }') });
  assert.ok(doc.getText().includes('gap: 20 }'));
  assert.strictEqual(doc.getText().length, before.length);
  // (and back from the code to the canvas: its same text, nothing new)
  const rev = editor.state.rev;
  await until('the edit taken in', () => editor.state.rev > rev);

  // the canvas's selection (bytes): selected in the code
  const s = Buffer.byteLength(doc.getText().slice(0, doc.getText().indexOf('<box style={{ width: "grow", flexWrap')));
  await editor.received({ type: 'select', text: s + ' ' + (s + 4) });
  const shown = vscode.window.visibleTextEditors.find((t) => t.document === doc);
  assert.ok(shown);
  assert.strictEqual(doc.getText(shown.selection), '<box');
  console.log('koivg: an edit and a selection from the canvas made in the code');
  await vscode.commands.executeCommand('workbench.action.files.revert');

  // Edit component (as the webview posts it, from team.jsx's MemberCard):
  // team-card.jsx in the code at its element, its canvas running team.jsx
  const team = path.join(folder, 'team.jsx'), card = path.join(folder, 'team-card.jsx');
  const cardText = require('fs').readFileSync(card, 'utf8');
  const cardAt = Buffer.byteLength(cardText.slice(0, cardText.indexOf('<box style')));
  await editor.received({ type: 'open', text: cardAt + '\t' + card + '\t' + team });
  const cardEditor = await until('its editor', () => [...api.editors].find((e) => e.document.uri.fsPath === card));
  await until('its run', () => cardEditor.state.rev !== null && cardEditor.state.ready, 60000);
  assert.strictEqual(cardEditor.state.error, null);
  const shownCard = vscode.window.visibleTextEditors.find((t) => t.document.uri.fsPath === card);
  assert.ok(shownCard);
  assert.strictEqual(shownCard.document.offsetAt(shownCard.selection.active), cardText.indexOf('<box style'));
  console.log('koivg: Edit component: team-card.jsx open at its element, team.jsx running it');
}

module.exports = { run };
