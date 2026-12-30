// The layout editor: a layout file (.kui.jsx, its data's file) opened, its
// components' trees in Layers, each previewed at two sizes side by side
// and in each of its variants (in kuis of their own: the layout's css its
// own; its props their samples, its hosts' fields Data's), a node picked
// there or in Layers; the Inspector (its attributes by their kinds, or
// bound to a prop, a host's field, a repeat's item), the Interface (the
// component's props, events, slots, variants, hosts, breakpoints, css),
// Data (its hosts' fields and samples: name.host.json); undo, redo, save.
//   kuiapp tools/layout-editor/editor.jsx      (editor.json: the file)
// Its data: { file, autosave, watch, hosts, shortcuts }: autosave writes the
// file (and its host.json) as it's edited (no Save), watch opens it again
// when its text changes underneath (VS Code's custom editor: the document's
// text its); hosts: its hosts' fields and samples given by the host (an
// engine's types: Unity's C#; given again, taken: a running game's values),
// host.json neither read nor written;
// shortcuts: its own undo and redo keys even when autosaving (a host whose
// undo isn't the document's).
import { mount, useState, useRef, useEffect, useData, addRules, pressed } from "kui";
import * as N from "kui:native";
import { Inspector, Interface, Data, attempt, styleWith } from "./panels.jsx";

addRules(`
:root { background: #f4f5f8; color: #1d2330; font-family: "Open Sans"; font-size: 13px; }
.editor { width: grow; height: grow; flex-direction: column; }
.toolbar { width: grow; height: 44px; padding: 0 12px; gap: 8px; align-items: center; background: #ffffff; border-color: #dde1e8; border-width: 0 0 1px 0; }
.title { font-weight: 700; }
.spacer { width: grow; }
/* (what's clicked: the pointer; buttons' text isn't selectable, kui's sheet's) */
button, select, .layer { cursor: pointer; }
button:disabled { cursor: default; }
.tool { padding: 4px 10px; border-radius: 5px; background: #e9ecf2; }
.tool:hover { background: #dde2ea; }
.tool.on { background: #3b82f6; color: #ffffff; }
.status { color: #6b7385; font-size: 12px; }
.status.bad { color: #c2410c; }
.main { width: grow; height: grow; }
.side { width: 260px; height: grow; flex-direction: column; background: #ffffff; padding: 10px; gap: 6px; overflow-y: scroll; }
.side.right { width: 380px; }
.heading { font-size: 11px; font-weight: 700; color: #6b7385; }
.row { gap: 6px; align-items: center; }
.layer { padding: 2px 6px; border-radius: 4px; user-select: none; }
.layer:hover { background: #eef1f6; }
.layer.picked { background: #dbe7fd; }
.layer-text { font-size: 12px; }
.previews { width: grow; height: grow; padding: 16px; gap: 16px; flex-wrap: wrap; align-content: start; overflow-y: scroll; }
.frame { flex-direction: column; gap: 4px; }
.canvas { border-color: #c9ced8; border-width: 1px; background: #ffffff; }
.field { flex-direction: column; gap: 2px; }
.label { font-size: 11px; color: #6b7385; }

.field { width: grow; }
.edit { min-width: 40px; background: #f7f8fa; border-color: #d4d8e0; border-width: 1px; border-radius: 4px; padding: 3px 6px; width: grow; font-size: 12px; }
.edit.long { height: 90px; }
.error { color: #c2410c; font-size: 11px; }
.section { flex-direction: column; gap: 8px; width: grow; }
.tabs { gap: 4px; }
.value { gap: 4px; align-items: center; width: grow; }
.value .row { width: grow; }
.bind { width: 110px; flex-shrink: 0; background: #eef1f6; border-radius: 4px; padding: 2px 4px; font-size: 11px; }
.swatch { width: 18px; height: 18px; border-radius: 4px; border-color: #c9ced8; border-width: 1px; }
.members { flex-direction: column; gap: 4px; width: grow; }
.members .row { width: grow; }
.key { width: 90px; font-size: 11px; color: #4b5263; }
.tool.small { padding: 1px 6px; font-size: 11px; }
.variants { flex-direction: column; gap: 6px; width: grow; }
.strip { gap: 12px; flex-wrap: wrap; }
.edit.size { width: 150px; flex-grow: 0; }
.edit.bad { border-color: #c2410c; }
.marked { font-size: 11px; color: #4b5263; }
.spot { background: #fde2d4; color: #c2410c; text-decoration: underline; }
.pins { flex-direction: column; gap: 2px; }
.tool.pin { width: 22px; padding: 2px 0; text-align: center; font-size: 10px; }
`);

// preview sizes to start with, and presets to add
const SIZES = [[640, 360], [360, 560]];
const PRESETS = [[1280, 720], [640, 360], [960, 540], [390, 844], [360, 560], [768, 1024], [320, 180]];
const SMALL = [320, 180];

// (a node's path from the root: the node last; null: not there)
function pathTo(node, id) {
  if (node.id === id) return [node];
  for (const c of node.children) {
    const p = pathTo(c, id);
    if (p) return [node, ...p];
  }
  return null;
}

function label(node) {
  if (node.kind === "text") return JSON.stringify(node.text);
  if (node.kind === "expr") return "{" + node.text + "}";
  if (node.kind === "comment") return "/* " + node.text + " */";
  const cls = node.attrs.find((a) => a[0] === "class");
  const each = node.attrs.find((a) => a[0] === "each");
  return "<" + node.tag + (cls && cls[2] === "string" ? " ." + cls[3].split(" ").join(".") : "") + ">" + (each ? " each " + each[1] : "");
}

function Layer({ node, depth, picked, onPick }) {
  return (
    <box style={{ flexDirection: "column" }}>
      <box class={node.id === picked ? "layer picked" : "layer"} style={{ paddingLeft: 6 + depth * 14 }} onClick={() => onPick(node.id)}>
        <text class="layer-text">{label(node)}</text>
      </box>
      {node.children.map((c) => <Layer key={c.id} node={c} depth={depth + 1} picked={picked} onPick={onPick} />)}
    </box>
  );
}

function Preview({ id, doc, component, size, picked, props, hosts, title, state, onPick, onDrag, onRemove }) {
  N.preview(id, doc, component, picked || 0, props, hosts, state);
  const hit = N.previewClicked(id);
  if (hit !== 0 && hit !== picked) onPick(hit);
  const drag = N.previewDrag(id);
  if (drag !== null) onDrag(id, drag);
  return (
    <box class="frame">
      <box class="row">
        <text class="label">{title}</text>
        {onRemove ? <button class="tool small" onClick={onRemove}>x</button> : null}
      </box>
      <canvas class="canvas" paint="kuilayout-preview" data={String(id)} draggable style={{ width: size[0], height: size[1] }} />
    </box>
  );
}

// (each variant's props: a bool's on, an enum's each value)
function variantsOf(variants, propTypes, samples) {
  const out = [];
  for (const name of Object.keys(variants || {})) {
    const prop = variants[name];
    const type = propTypes[prop] ? propTypes[prop].type : "bool";
    const m = /^enum<(.*)>$/.exec(type);
    if (m) for (const v of m[1].split("|")) out.push({ title: name + ": " + v, props: { ...samples, [prop]: v } });
    else out.push({ title: name, props: { ...samples, [prop]: true } });
  }
  return out;
}

// (the hosts' samples: { binding: { field: sample } })
function hostSamples(hosts) {
  const out = {};
  for (const b of Object.keys(hosts)) {
    out[b] = {};
    for (const f of Object.keys(hosts[b])) out[b][f] = hosts[b][f].sample;
  }
  return out;
}

function Editor() {
  const data = useData() || {};
  // (its data's file; on the web, the page's copy of the examples)
  const [opened] = useState(() => {
    for (const f of [data.file, "examples/apps/hud.kui.jsx", "/apps/hud.kui.jsx"]) {
      if (!f) continue;
      try {
        return { file: f, doc: N.editOpen(f) };
      } catch (e) {
        // (not there: the next)
      }
    }
    throw new Error("no layout file to open (editor.json's file)");
  });
  const { file, doc } = opened;
  const hosted = { autosave: !!data.autosave, watch: !!data.watch, hosts: data.hosts && typeof data.hosts === "object" ? data.hosts : null,
    shortcuts: !!data.shortcuts };
  const hostFile = file.replace(/\.kui\.jsx$/, "") + ".host.json";
  const names = N.editComponents(doc);
  const [component, setComponent] = useState(names[names.length - 1]);
  const [picked, setPicked] = useState(0);
  // previews' sizes (editable), the selection's state forced in them
  // (sizes kept beside the layout: name.editor.json)
  const [sizes, setSizesNow] = useState(() => {
    try {
      const saved = JSON.parse(N.editReadFile(opened.file.replace(/\.kui\.jsx$/, "") + ".editor.json") || "null");
      return saved && Array.isArray(saved.sizes) && saved.sizes.length > 0 ? saved.sizes : SIZES;
    } catch (e) {
      return SIZES;
    }
  });
  const setSizes = (next) => {
    setSizesNow(next);
    try { N.editWriteFile(opened.file.replace(/\.kui\.jsx$/, "") + ".editor.json", JSON.stringify({ sizes: next }) + "\n"); } catch (e) { /* read-only: kept for now */ }
  };
  const [forced, setForced] = useState("");
  const [sizeText, setSizeText] = useState("");
  const [tab, setTab] = useState("inspector");
  const [error, setError] = useState(null);
  const [hosts, setHosts] = useState(() => {
    if (hosted.hosts) return hosted.hosts;
    const text = N.editReadFile(hostFile);
    try { return text ? JSON.parse(text) : {}; } catch (e) { return {}; }
  });
  // (given by the host again: its new fields and samples, a running game's
  // values say; the panel's edits to them kept only till then)
  const givenHosts = hosted.hosts ? JSON.stringify(hosted.hosts) : null;
  useEffect(() => {
    if (givenHosts !== null) setHosts(JSON.parse(givenHosts));
  }, [givenHosts]);
  // (given by the host: its types' as they are now, not this file's)
  const writeHosts = () => {
    if (!hosted.hosts && Object.keys(hosts).length > 0) N.editWriteFile(hostFile, JSON.stringify(hosts, null, 2) + "\n");
  };
  // (saved: its text (and its hosts') as written; edited: another, even if
  // undone back)
  const [saved, setSaved] = useState(() => N.editText(doc) + JSON.stringify(hosts));
  const save = () => attempt(setError, () => {
    N.editSave(doc, file);
    writeHosts();
    setSaved(N.editText(doc) + JSON.stringify(hosts));
  });
  // (shortcuts, the focus not in a field (a field's undo its own): Cmd or
  // Ctrl with Z undo, with Shift+Z or Y redo, with S save; hosted (VS
  // Code), its own undo and save the document's)
  if (!hosted.autosave || hosted.shortcuts) {
    if (pressed("mod+z")) N.editHistory(doc, "undo");
    if (pressed("shift+mod+z") || pressed("ctrl+y")) N.editHistory(doc, "redo");
    if (!hosted.autosave && pressed("mod+s")) save();
  }
  const steps = N.editHistory(doc, "steps");
  const clean = N.editText(doc) + JSON.stringify(hosts) === saved;
  const c = Math.max(0, names.indexOf(component));
  const tree = N.editTree(doc, component);
  const problems = N.editCheck(doc);
  const path = tree && picked ? pathTo(tree, picked) : null;
  const node = path ? path[path.length - 1] : null;
  const parent = path && path.length > 1 ? path[path.length - 2] : null;
  const propTypes = N.editPartValue(doc, c, "props") || {};
  const samples = N.editSamples(doc, c);
  const hostValues = hostSamples(hosts);
  const can = (repeat) => {
    const out = Object.keys(propTypes);
    for (const b of Object.keys(hosts)) for (const f of Object.keys(hosts[b])) out.push(b + "." + f);
    if (repeat) out.push("item", "index", "last");
    return out;
  };
  // (a host's field bound: its binding among the component's hosts)
  const onBind = (binding) => attempt(setError, () => {
    const now = N.editPartValue(doc, c, "hosts") || [];
    if (!now.includes(binding)) N.editSetPart(doc, c, "hosts", JSON.stringify([...now, binding]));
  });
  const add = (kind, what) => attempt(setError, () => {
    if (!node || node.kind !== "element") return;
    setPicked(N.editInsert(doc, picked, node.children.length, kind, what));
  });
  // (into the element before it, last; out of its parent, after it)
  const indent = () => attempt(setError, () => {
    if (!parent) return;
    const at = parent.children.findIndex((x) => x.id === picked);
    const before = at > 0 ? parent.children[at - 1] : null;
    if (before && before.kind === "element" && /^[a-z]/.test(before.tag) && before.tag !== "text" && before.tag !== "button")
      N.editMove(doc, picked, before.id, before.children.length);
  });
  const outdent = () => attempt(setError, () => {
    if (!path || path.length < 3) return;
    const grand = path[path.length - 3];
    N.editMove(doc, picked, grand.id, grand.children.findIndex((x) => x.id === parent.id) + 1);
  });
  const shift = (by) => attempt(setError, () => {
    if (!parent) return;
    const at = parent.children.findIndex((x) => x.id === picked) + by;
    if (at >= 0 && at < parent.children.length) N.editMove(doc, picked, parent.id, at);
  });
  const variants = variantsOf(N.editPartValue(doc, c, "variants"), propTypes, samples);
  // hosted (VS Code): what it last wrote or read (its own writes aren't a
  // change underneath); written as it changes; read again, now and then,
  // when it's not what it wrote
  const known = useRef(null);
  const frames = useRef(0);
  // (a drag in a preview, while it's held)
  const dragging = useRef(null);
  const text = N.editText(doc);
  if (known.current === null) {
    known.current = text;
    console.log("kuilayout: opened " + file);
  }
  // (a drag's edits saved when it's let go)
  if (hosted.autosave && dragging.current === null && text !== known.current) {
    N.editSave(doc, file);
    writeHosts();
    known.current = text;
    console.log("kuilayout: saved " + file);
  }
  if (hosted.watch && ++frames.current % 15 === 0) {
    const now = N.editReadFile(file);
    if (now !== null && now !== known.current) {
      try {
        N.editOpen(file);
        known.current = N.editText(doc);
        setPicked(0);
        console.log("kuilayout: reloaded " + file);
      } catch (e) {
        // (not a layout now: kept as it was, the error shown, until it is)
        known.current = now;
        setError("the file: " + String(e.message || e));
      }
    }
  }
  // a drag in a preview: on the selection's handle, its size (its style's
  // width and height), padding, gap or a grid track, or (in an anchor
  // parent) its offsets: each applied as it's dragged, the drag one step of
  // the history; else the node under where it began moved where it's
  // dropped (into the element under the pointer, or beside it; a line shows
  // where)
  const onDrag = (id, drag) => attempt(setError, () => {
    if (drag.phase === "start") {
      // (the selection's handles its; an anchored element's drag, or a move,
      // what it began on, picked as it begins)
      const moved = drag.handle && drag.handle !== "anchor" ? picked : drag.node || picked;
      dragging.current = { node: moved, handle: drag.handle, box: N.previewBox(id, moved), model: N.previewBoxModel(id, moved),
        anchor: N.previewAnchor(id, moved), moved: false, group: false };
      if (moved && moved !== picked) setPicked(moved);
      return;
    }
    const d = dragging.current;
    if (d === null) return;
    if (!d.node) { if (drag.phase === "end") dragging.current = null; return; }
    const dx = drag.x - drag.fromX, dy = drag.y - drag.fromY;
    // (a click on a handle no edit: a drag once it's gone a pixel or two)
    d.moved = d.moved || Math.abs(dx) + Math.abs(dy) >= (d.handle === "anchor" ? 2 : d.handle ? 1 : 4);
    if (drag.phase === "move") {
      if (!d.handle) N.previewDrop(id, drag.x, drag.y, d.node, true);
      else if (d.moved) {
        if (!d.group) { N.editHistory(doc, "begin"); d.group = true; }
        // (its edits so far one, the next a step of their own, if this throws)
        try { dragEdit(d, dx, dy); } catch (e) { N.editHistory(doc, "end"); d.group = false; dragging.current = null; throw e; }
      }
      return;
    }
    dragging.current = null;
    if (d.handle) {
      try { if (d.moved) dragEdit(d, dx, dy); } finally { if (d.group) N.editHistory(doc, "end"); }
      return;
    }
    if (!d.moved) return;
    const drop = N.previewDrop(id, drag.x, drag.y, d.node, false);
    if (drop && drop.parent !== d.node) N.editMove(doc, d.node, drop.parent, drop.index);
  });
  // (a handle's drag dx, dy from where it began: its edit, from what the
  // node was then)
  const dragEdit = (d, dx, dy) => {
    const found = pathTo(tree, d.node);
    const target = found ? found[found.length - 1] : null;
    if (!target || target.kind !== "element") return;
    const px = (v) => String(Math.max(0, Math.round(v)));
    const m = d.model;
    if (d.handle === "size" && d.box) {
      N.editSetAttr(doc, d.node, "style", styleWith(target, { width: px(d.box.width + dx), height: px(d.box.height + dy) }));
      return;
    }
    if (d.handle.startsWith("padding-") && m) {
      const side = d.handle.slice(8);
      const now = { left: m.padding[0] + dx, top: m.padding[1] + dy, right: m.padding[2] - dx, bottom: m.padding[3] - dy };
      N.editSetAttr(doc, d.node, "style", styleWith(target, { ["padding" + side[0].toUpperCase() + side.slice(1)]: px(now[side]) }));
      return;
    }
    if (d.handle === "gap" && m) {
      N.editSetAttr(doc, d.node, "style", styleWith(target, { gap: px(m.gaps[0] + (m.row ? dx : dy)) }));
      return;
    }
    if ((d.handle.startsWith("column:") || d.handle.startsWith("row:")) && m) {
      // (its tracks as laid out when it began, the one dragged wider or
      // narrower)
      const columns = d.handle.startsWith("column:");
      const i = Number(d.handle.split(":")[1]);
      const key = columns ? "gridTemplateColumns" : "gridTemplateRows";
      const laid = columns ? m.columns : m.rows;
      const size = Math.max(0, Math.round(laid[i] + (columns ? dx : dy))) + "px";
      // (its style's own list of tracks, one a track: only the one dragged
      // changed (1fr, auto kept); else (its css's, a repeat()): all in px)
      const style = target.attrs.find((a) => a[0] === "style");
      const member = style && style[2] === "object" ? style[4].find((mm) => mm[0] === key) : null;
      let tokens = null;
      try { tokens = member ? N.editValue(member[1]) : null; } catch (e) { tokens = null; }
      tokens = typeof tokens === "string" && !tokens.includes("(") ? tokens.trim().split(/\s+/) : null;
      const list = tokens !== null && tokens.length === laid.length ? tokens.map((t, k) => (k === i ? size : t))
        : laid.map((t, k) => (k === i ? size : Math.max(0, Math.round(t)) + "px"));
      N.editSetAttr(doc, d.node, "style", styleWith(target, { [key]: JSON.stringify(list.join(" ")) }));
      return;
    }
    if (d.handle === "anchor" && d.anchor) {
      const pair = (v) => JSON.stringify(Math.round(v[0] + dx) + "px " + Math.round(v[1] + dy) + "px");
      // (offset-max only where it's stretched: else it's its size's)
      const a = d.anchor, stretched = a.anchorMin[0] !== a.anchorMax[0] || a.anchorMin[1] !== a.anchorMax[1];
      N.editSetAttr(doc, d.node, "style", styleWith(target, stretched ? { offsetMin: pair(a.offsetMin), offsetMax: pair(a.offsetMax) } : { offsetMin: pair(a.offsetMin) }));
    }
  };
  return (
    <box class="editor">
      <box class="toolbar">
        <text class="title">{file.split("/").pop()}</text>
        {names.map((n) => <button key={n} class={n === component ? "tool on" : "tool"} onClick={() => { setComponent(n); setPicked(0); }}>{n}</button>)}
        <box class="spacer" />
        <text class={problems.length > 0 ? "status bad" : "status"}>
          {problems.length > 0 ? problems.length + " problem" + (problems.length > 1 ? "s: " : ": ") + problems[0].line + ":" + problems[0].column + " " + problems[0].message
            : clean ? "saved" : "edited"}
        </text>
        <button class="tool" disabled={!N.editHistory(doc, "canUndo")} onClick={() => N.editHistory(doc, "undo")}>Undo</button>
        <button class="tool" disabled={!N.editHistory(doc, "canRedo")} onClick={() => N.editHistory(doc, "redo")}>Redo</button>
        {/* (the web: its file given the viewer to keep, as Save keeps it only in the page) */}
        <button class="tool" onClick={() => attempt(setError, () => {
          if (!N.editDownload(file.split("/").pop(), N.editText(doc))) setError("Download is the web's: Save writes the file here");
          else if (Object.keys(hosts).length > 0) N.editDownload(hostFile.split("/").pop(), JSON.stringify(hosts, null, 2) + "\n");
        })}>Download</button>
        <button class="tool" onClick={() => attempt(setError, () => {
          // (plain JSX beside it: name.jsx, no longer the layout editor's)
          const out = file.replace(/\.kui\.jsx$/, "") + ".jsx";
          N.editWriteFile(out, N.editExport(doc));
          setError("exported " + out.split("/").pop());
        })}>Export JSX</button>
        <button class="tool" onClick={save}>Save</button>
      </box>
      <box class="main">
        <box class="side">
          <text class="heading">LAYERS</text>
          <box class="row">
            <button class="tool" onClick={() => add("element", "box")}>+ box</button>
            <button class="tool" onClick={() => add("element", "text")}>+ text</button>
            <button class="tool" onClick={() => add("text", "Text")}>+ "..."</button>
          </box>
          <box class="row">
            <button class="tool" onClick={() => shift(-1)}>Up</button>
            <button class="tool" onClick={() => shift(1)}>Down</button>
            <button class="tool" onClick={indent}>In</button>
            <button class="tool" onClick={outdent}>Out</button>
            <button class="tool" onClick={() => attempt(setError, () => { if (parent) { N.editRemove(doc, picked); setPicked(parent.id); } })}>Delete</button>
          </box>
          {tree ? <Layer node={tree} depth={0} picked={picked} onPick={setPicked} /> : null}
        </box>
        <box class="previews">
          <box class="row">
            <text class="heading">SIZES</text>
            <input key={"size:" + sizes.length} class="edit size" defaultValue="" placeholder="800 x 600 (Enter)" onSubmit={(e) => {
              const m = /^\s*(\d+)\s*[x, ]\s*(\d+)\s*$/.exec(e.value);
              if (m) setSizes([...sizes, [Number(m[1]), Number(m[2])]]);
            }} />
            <select class="bind" value="" onChange={(e) => { if (e.value !== "") setSizes([...sizes, e.value.split("x").map(Number)]); }}>
              <option value="">preset...</option>
              {PRESETS.map((p) => <option key={p.join("x")} value={p.join("x")}>{p[0] + " x " + p[1]}</option>)}
            </select>
            <text class="heading">STATE</text>
            <select class="bind" value={forced} onChange={(e) => setForced(e.value)}>
              <option value="">as is</option>
              <option value="hover">:hover</option>
              <option value="active">:active</option>
            </select>
          </box>
          {sizes.slice(0, 1).map((size, i) => (
            <Preview key={"s" + i} id={i} doc={doc} component={component} size={size} picked={picked} props={samples} hosts={hostValues}
              state={forced} title={size[0] + " x " + size[1]} onPick={setPicked} onDrag={onDrag}
              onRemove={sizes.length > 1 ? () => setSizes(sizes.filter((_, j) => j !== i)) : null} />
          ))}
          {variants.length > 0 ? (
            <box class="variants">
              <text class="heading">VARIANTS</text>
              <box class="strip">
                {variants.slice(0, 16).map((v, i) => (
                  <Preview key={v.title} id={16 + i} doc={doc} component={component} size={SMALL} picked={picked} props={v.props} hosts={hostValues}
                    state={forced} title={v.title} onPick={setPicked} onDrag={onDrag} />
                ))}
              </box>
            </box>
          ) : null}
          {sizes.slice(1, 16).map((size, j) => (
            <Preview key={"s" + (j + 1)} id={j + 1} doc={doc} component={component} size={size} picked={picked} props={samples} hosts={hostValues}
              state={forced} title={size[0] + " x " + size[1]} onPick={setPicked} onDrag={onDrag}
              onRemove={() => setSizes(sizes.filter((_, k) => k !== j + 1))} />
          ))}
        </box>
        <box class="side right">
          <box class="tabs">
            {["inspector", "interface", "data"].map((t) => <button key={t} class={t === tab ? "tool on" : "tool"} onClick={() => setTab(t)}>{t[0].toUpperCase() + t.slice(1)}</button>)}
          </box>
          {error ? <text class="error">{error}</text> : null}
          {tab === "inspector" ? <Inspector doc={doc} node={node} path={path || []} steps={steps} can={can} onBind={onBind} setError={setError} error={null} /> : null}
          {tab === "interface" ? <Interface doc={doc} component={component} steps={steps} setError={setError} /> : null}
          {tab === "data" ? <Data hosts={hosts} setHosts={setHosts} steps={steps} /> : null}
        </box>
      </box>
    </box>
  );
}

mount(<Editor />);
