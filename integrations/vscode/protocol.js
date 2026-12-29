// The extension's pure parts (no vscode): offsets between UTF-8 bytes (the
// editor's) and UTF-16 code units (VS Code's), the one edit between two
// texts, and the files a document's webview is given.
'use strict';

const fs = require('fs');
const path = require('path');

// a UTF-16 index of text -> its UTF-8 byte offset
function byteOffset(text, index) {
  return Buffer.byteLength(text.slice(0, index), 'utf8');
}

// a UTF-8 byte offset of text -> its UTF-16 index (an offset inside a code
// point: that code point's start)
function charIndex(text, bytes) {
  const buf = Buffer.from(text, 'utf8');
  let b = Math.max(0, Math.min(bytes, buf.length));
  while (b > 0 && b < buf.length && (buf[b] & 0xc0) === 0x80) b--;
  return buf.subarray(0, b).toString('utf8').length;
}

// the one replacement taking from to to: { start, end, text } (UTF-16
// indices of from), or null when they're the same; never splitting a
// surrogate pair
function diff(from, to) {
  if (from === to) return null;
  let pre = 0;
  const max = Math.min(from.length, to.length);
  while (pre < max && from.charCodeAt(pre) === to.charCodeAt(pre)) pre++;
  if (pre > 0 && isHigh(from.charCodeAt(pre - 1))) pre--;
  let post = 0;
  while (post < from.length - pre && post < to.length - pre && from.charCodeAt(from.length - 1 - post) === to.charCodeAt(to.length - 1 - post)) post++;
  if (post > 0 && isLow(from.charCodeAt(from.length - post))) post--;
  return { start: pre, end: from.length - post, text: to.slice(pre, to.length - post) };
}

function isHigh(c) { return c >= 0xd800 && c <= 0xdbff; }
function isLow(c) { return c >= 0xdc00 && c <= 0xdfff; }

// the files beside a document its run may read: .jsx, .js and .json in its
// folder and below (not node_modules or dot folders), up to depth and max
function sourceFiles(dir, depth = 3, max = 400) {
  const out = [];
  const walk = (d, level) => {
    let entries;
    try { entries = fs.readdirSync(d, { withFileTypes: true }); } catch { return; }
    for (const e of entries) {
      if (out.length >= max) return;
      if (e.name.startsWith('.') || e.name === 'node_modules') continue;
      const p = path.join(d, e.name);
      if (e.isDirectory()) { if (level < depth) walk(p, level + 1); }
      else if (/\.(jsx|js|json)$/.test(e.name)) out.push(p);
    }
  };
  walk(dir, 0);
  return out;
}

// the webview's file system path for a file (its own, on any platform)
function webPath(file) {
  const p = file.split(path.sep).join('/');
  return /^[A-Za-z]:/.test(p) ? '/' + p[0].toLowerCase() + p.slice(2) : p;
}

// webPath's inverse
function fsPath(web) {
  if (path.sep === '\\' && /^\/[a-z]\//.test(web)) return web[1] + ':' + web.slice(2).split('/').join('\\');
  return web;
}

module.exports = { byteOffset, charIndex, diff, sourceFiles, webPath, fsPath };
