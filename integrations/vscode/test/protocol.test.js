// protocol.js: the files a preview is given, and their paths.
'use strict';

const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { sourceFiles, webPath } = require('../protocol');

// files: .jsx, .js, .json below, not node_modules or dot folders
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'koivg-vscode-'));
for (const f of ['app.jsx', 'app.json', 'lib/card.jsx', 'lib/util.js', 'notes.md', 'node_modules/x/index.js', '.git/config.json']) {
  fs.mkdirSync(path.dirname(path.join(dir, f)), { recursive: true });
  fs.writeFileSync(path.join(dir, f), '');
}
const found = sourceFiles(dir).map((f) => path.relative(dir, f).split(path.sep).join('/')).sort();
assert.deepStrictEqual(found, ['app.json', 'app.jsx', 'lib/card.jsx', 'lib/util.js']);
fs.rmSync(dir, { recursive: true });
assert.strictEqual(webPath('/a/b.jsx'), '/a/b.jsx');

console.log('protocol: ok');
