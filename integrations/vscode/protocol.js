// The extension's pure parts (no vscode): the files a document's preview is
// given, and their paths in its file system.
'use strict';

const fs = require('fs');
const path = require('path');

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

module.exports = { sourceFiles, webPath };
