// The extension in VS Code (code --extensionTestsPath), kuiapp started once:
// kanban's preview beside it; a change typed (not saved) run, an error typed
// told and fixed; team.jsx made the active editor, the preview following it
// (the same kuiapp) and running it again as the card it imports changes on
// disk; locked, it stays. (The renderers: test/webview.html, in a browser.)
'use strict';

const vscode = require('vscode');
const assert = require('node:assert');
const fs = require('fs');
const path = require('path');
const { webPath } = require('../../protocol');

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
  const ext = vscode.extensions.all.find((e) => e.packageJSON.name === 'koivg-preview');
  const doc = await vscode.workspace.openTextDocument(uri);
  await vscode.window.showTextDocument(doc, vscode.ViewColumn.One);
  await vscode.workspace.getConfiguration('koivg').update('backend', 'webgpu', vscode.ConfigurationTarget.Global);
  const { preview } = await ext.activate();
  const started = Date.now();
  await vscode.commands.executeCommand('koivg.openToSide', uri);
  await until('kanban run', () => preview.state.watching === webPath(uri.fsPath), 90000);
  assert.strictEqual(preview.state.error, null);
  console.log('koivg: kanban run with', preview.state.backend, 'in', Date.now() - started, 'ms');

  // typed in the code (not saved): run again
  const at = doc.getText().indexOf('gap: 4 }');
  const typed = new vscode.WorkspaceEdit();
  typed.replace(uri, new vscode.Range(doc.positionAt(at + 5), doc.positionAt(at + 6)), '12');
  await vscode.workspace.applyEdit(typed);
  await until('the change run', () => preview.state.reloads > 0);
  assert.strictEqual(preview.state.error, null);
  console.log('koivg: a typed change run');

  // an error typed: told; fixed: run again, no error
  const broken = new vscode.WorkspaceEdit();
  broken.insert(uri, doc.positionAt(doc.getText().indexOf('<box')), '<<');
  await vscode.workspace.applyEdit(broken);
  await until('the error told', () => preview.state.error !== null);
  const reloads = preview.state.reloads;
  const fixed = new vscode.WorkspaceEdit();
  const bad = doc.getText().indexOf('<<');
  fixed.delete(uri, new vscode.Range(doc.positionAt(bad), doc.positionAt(bad + 2)));
  await vscode.workspace.applyEdit(fixed);
  await until('the fix run', () => preview.state.reloads > reloads);
  assert.strictEqual(preview.state.error, null);
  console.log('koivg: an error told, and its fix run');

  // team.jsx the active editor: the preview follows it, in the same kuiapp
  const team = vscode.Uri.file(path.join(folder, 'team.jsx'));
  const switched = Date.now();
  await vscode.window.showTextDocument(await vscode.workspace.openTextDocument(team), vscode.ViewColumn.One);
  await until('team.jsx run', () => preview.state.watching === webPath(team.fsPath));
  assert.strictEqual(preview.state.error, null);
  assert.strictEqual(preview.state.starts, 1);
  console.log('koivg: the preview followed to team.jsx in', Date.now() - switched, 'ms, koivg started once');

  // team-card.jsx (its import) changed on disk: run again
  const card = path.join(folder, 'team-card.jsx');
  fs.writeFileSync(card, fs.readFileSync(card, 'utf8').replace('gap: 4', 'gap: 6'));
  await until('its import run', () => preview.state.reloads > 0);
  assert.strictEqual(preview.state.error, null);
  console.log('koivg: team.jsx run again as team-card.jsx changed');

  // locked: kanban made active, the preview stays on team.jsx
  await vscode.commands.executeCommand('koivg.toggleLock');
  await vscode.window.showTextDocument(doc, vscode.ViewColumn.One);
  await sleep(1000);
  assert.strictEqual(preview.state.watching, webPath(team.fsPath));
  assert.ok(preview.panel.title.includes('locked'));
  await vscode.commands.executeCommand('koivg.toggleLock');
  console.log('koivg: locked, the preview stayed on team.jsx');

  // the layout editor on hud.kui.jsx (a custom editor): opened in it; the
  // document changed in VS Code (as typed): the editor opens it again
  const hud = vscode.Uri.file(path.join(folder, 'hud.kui.jsx'));
  await vscode.commands.executeCommand('vscode.openWith', hud, 'koivg.layoutEditor', vscode.ViewColumn.Two);
  const layout = await until('the layout editor', () => ext.exports.layouts.open.get(hud.fsPath), 30000);
  await until('the layout opened', () => layout.opened > 0, 90000);
  assert.strictEqual(layout.error, null);
  console.log('koivg: hud.kui.jsx opened in the layout editor');
  const hudDoc = await vscode.workspace.openTextDocument(hud);
  const key = hudDoc.getText().indexOf("Find the miller's key");
  const change = new vscode.WorkspaceEdit();
  change.replace(hud, new vscode.Range(hudDoc.positionAt(key), hudDoc.positionAt(key + 21)), 'Find the old key');
  await vscode.workspace.applyEdit(change);
  await until('the layout read again', () => layout.reloads > 0);
  assert.strictEqual(layout.error, null);
  console.log('koivg: the layout editor took in a change typed in VS Code');
}

module.exports = { run };
