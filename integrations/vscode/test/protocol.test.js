// protocol.js: offsets between bytes and UTF-16, the one edit between two
// texts (applying it gives the other, for random edits), the files given.
'use strict';

const assert = require('node:assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { byteOffset, charIndex, diff, sourceFiles, webPath } = require('../protocol');

// offsets: ASCII, 2-, 3- and 4-byte code points (a surrogate pair)
const text = 'aé中😀b';
assert.deepStrictEqual([0, 1, 2, 3, 5, 6].map((i) => byteOffset(text, i)), [0, 1, 3, 6, 10, 11]);
assert.deepStrictEqual([0, 1, 3, 6, 10, 11].map((b) => charIndex(text, b)), [0, 1, 2, 3, 5, 6]);
// (inside a code point: its start)
assert.strictEqual(charIndex(text, 2), 1);
assert.strictEqual(charIndex(text, 8), 3);
assert.strictEqual(charIndex(text, 99), 6);

// diff
assert.strictEqual(diff('same', 'same'), null);
assert.deepStrictEqual(diff('<a gap={4}/>', '<a gap={24}/>'), { start: 8, end: 8, text: '2' });
assert.deepStrictEqual(diff('abc', ''), { start: 0, end: 3, text: '' });
// (never splitting a pair: two emoji sharing a high surrogate)
const d = diff('x😀', 'x😁');
assert.deepStrictEqual(d, { start: 1, end: 3, text: '😁' });
let seed = 7;
const rand = (n) => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed % n; };
const alphabet = ['a', 'b', ' ', '\n', 'é', '😀', '<', '>'];
for (let k = 0; k < 2000; k++) {
  let from = '';
  for (let i = rand(30); i > 0; i--) from += alphabet[rand(alphabet.length)];
  let to = from;
  for (let n = rand(3); n >= 0; n--) {
    const a = rand(to.length + 1), b = a + rand(to.length - a + 1);
    let ins = '';
    for (let i = rand(4); i > 0; i--) ins += alphabet[rand(alphabet.length)];
    to = to.slice(0, a) + ins + to.slice(b);
  }
  const r = diff(from, to);
  if (from === to) { assert.strictEqual(r, null); continue; }
  assert.strictEqual(from.slice(0, r.start) + r.text + from.slice(r.end), to);
  assert.ok(!(r.start > 0 && from.charCodeAt(r.start - 1) >= 0xd800 && from.charCodeAt(r.start - 1) <= 0xdbff));
}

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
