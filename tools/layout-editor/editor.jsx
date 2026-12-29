// The layout editor (first pass): a layout file (.kui.jsx, its data's file)
// opened, its components' trees in Layers, each previewed at two sizes
// side by side (in kuis of their own: the layout's css its own), a node
// picked there or in Layers, its attributes and text edited in the
// Inspector (each an expression: "slot", 12, eq(index, picked)), the
// component's parts (its interface and css) under it; undo, redo, save.
//   kuiapp tools/layout-editor/editor.jsx      (editor.json: the file)
import { mount, useState, useData, addRules } from "kui";
import * as N from "kui:native";

addRules(`
:root { background: #f4f5f8; color: #1d2330; font-family: "Open Sans"; font-size: 13px; }
.editor { width: grow; height: grow; flex-direction: column; }
.toolbar { width: grow; height: 44px; padding: 0 12px; gap: 8px; align-items: center; background: #ffffff; border-color: #dde1e8; border-width: 0 0 1px 0; }
.title { font-weight: 700; }
.spacer { width: grow; }
.tool { padding: 4px 10px; border-radius: 5px; background: #e9ecf2; }
.tool:hover { background: #dde2ea; }
.tool.on { background: #3b82f6; color: #ffffff; }
.status { color: #6b7385; font-size: 12px; }
.status.bad { color: #c2410c; }
.main { width: grow; height: grow; }
.side { width: 260px; height: grow; flex-direction: column; background: #ffffff; padding: 10px; gap: 6px; overflow-y: scroll; }
.side.right { width: 340px; }
.heading { font-size: 11px; font-weight: 700; color: #6b7385; }
.row { gap: 6px; align-items: center; }
.layer { padding: 2px 6px; border-radius: 4px; }
.layer:hover { background: #eef1f6; }
.layer.picked { background: #dbe7fd; }
.layer-text { font-size: 12px; }
.previews { width: grow; height: grow; padding: 16px; gap: 16px; flex-wrap: wrap; align-content: start; overflow-y: scroll; }
.frame { flex-direction: column; gap: 4px; }
.canvas { border-color: #c9ced8; border-width: 1px; background: #ffffff; }
.field { flex-direction: column; gap: 2px; }
.label { font-size: 11px; color: #6b7385; }

.field { width: grow; }
.edit { background: #f7f8fa; border-color: #d4d8e0; border-width: 1px; border-radius: 4px; padding: 3px 6px; width: grow; font-size: 12px; }
.edit.long { height: 90px; }
.error { color: #c2410c; font-size: 11px; }
`);

const SIZES = [[640, 360], [360, 560]];
const PARTS = ["props", "events", "slots", "variants", "hosts", "breakpoints", "css"];

// (an edit: done, else its error shown)
function attempt(setError, f) {
  try {
    f();
    setError(null);
  } catch (e) {
    setError(String(e.message || e));
  }
}

function label(node) {
  if (node.kind === "text") return JSON.stringify(node.text);
  if (node.kind === "expr") return "{" + node.text + "}";
  if (node.kind === "comment") return "/* " + node.text + " */";
  const cls = node.attrs.find((a) => a[0] === "class");
  return "<" + node.tag + (cls ? " ." + cls[1].replace(/^"|"$/g, "").split(" ").join(".") : "") + ">";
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

// (a node's place: its parent, its index, by id)
function find(node, id, parent) {
  if (node.id === id) return { node, parent };
  for (const c of node.children) {
    const f = find(c, id, node);
    if (f) return f;
  }
  return null;
}

function Field({ name, value, steps, multiline, onApply }) {
  const props = { key: name + ":" + steps, class: multiline ? "edit long" : "edit", defaultValue: value, onSubmit: (e) => onApply(e.value) };
  return (
    <box class="field">
      <text class="label">{name}</text>
      {multiline ? <textarea {...props} /> : <input {...props} />}
    </box>
  );
}

function Inspector({ doc, tree, picked, component, steps, setError, error }) {
  const [attr, setAttr] = useState("");
  const found = tree && picked ? find(tree, picked, null) : null;
  const node = found ? found.node : null;
  return (
    <box class="side right">
      <text class="heading">INSPECTOR</text>
      {error ? <text class="error">{error}</text> : null}
      {node === null ? <text class="label">Pick a node in Layers or a preview.</text> : null}
      {node && node.kind === "element" ? <text class="title">{"<" + node.tag + ">"}</text> : null}
      {node && node.kind === "element"
        ? node.attrs.map(([name, value]) => (
          <Field key={node.id + ":" + name} name={name} value={value} steps={steps}
            onApply={(v) => attempt(setError, () => N.editSetAttr(doc, node.id, name, v.trim() === "" ? null : v))} />
        ))
        : null}
      {node && node.kind === "element" ? (
        <box class="field">
          <text class="label">new attribute (name, Enter; then its value)</text>
          <input key={"new:" + node.id + ":" + steps} class="edit" defaultValue="" onSubmit={(e) => {
            const name = e.value.trim();
            if (name !== "") attempt(setError, () => N.editSetAttr(doc, node.id, name, "\"\""));
          }} />
        </box>
      ) : null}
      {node && node.kind !== "element" ? (
        <Field name={node.kind === "expr" ? "expression" : "text"} value={node.text} steps={steps}
          onApply={(v) => attempt(setError, () => N.editSetText(doc, node.id, v))} />
      ) : null}
      <text class="heading" style={{ marginTop: 12 }}>{"COMPONENT " + component}</text>
      {PARTS.map((part) => (
        <Field key={part} name={part + (part === "css" ? " (Ctrl+Enter)" : " (Ctrl+Enter)")} value={N.editPart(doc, componentIndex(doc, component), part)}
          steps={steps} multiline
          onApply={(v) => attempt(setError, () => N.editSetPart(doc, componentIndex(doc, component), part, v))} />
      ))}
    </box>
  );
}

function componentIndex(doc, name) {
  return Math.max(0, N.editComponents(doc).indexOf(name));
}

function Preview({ id, doc, component, size, picked, onPick }) {
  N.preview(id, doc, component, picked || 0);
  const hit = N.previewClicked(id);
  if (hit !== 0 && hit !== picked) onPick(hit);
  return (
    <box class="frame">
      <text class="label">{size[0] + " x " + size[1]}</text>
      <canvas class="canvas" paint="kuilayout-preview" data={String(id)} style={{ width: size[0], height: size[1] }} />
    </box>
  );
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
  const names = N.editComponents(doc);
  const [component, setComponent] = useState(names[names.length - 1]);
  const [picked, setPicked] = useState(0);
  const [error, setError] = useState(null);
  // (saved: its text as it was written; edited: another, even if undone back)
  const [saved, setSaved] = useState(() => N.editText(doc));
  const steps = N.editHistory(doc, "steps");
  const clean = N.editText(doc) === saved;
  const tree = N.editTree(doc, component);
  const problems = N.editCheck(doc);
  const found = tree && picked ? find(tree, picked, null) : null;
  // the picked node's edits: a child added, removed, moved among its siblings
  const add = (kind, what) => attempt(setError, () => {
    if (!found || found.node.kind !== "element") return;
    setPicked(N.editInsert(doc, picked, found.node.children.length, kind, what));
  });
  const shift = (by) => attempt(setError, () => {
    if (!found || !found.parent) return;
    const at = found.parent.children.findIndex((c) => c.id === picked) + by;
    if (at >= 0 && at < found.parent.children.length) N.editMove(doc, picked, found.parent.id, at);
  });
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
        <button class="tool" onClick={() => attempt(setError, () => { N.editSave(doc, file); setSaved(N.editText(doc)); })}>Save</button>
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
            <button class="tool" onClick={() => attempt(setError, () => { if (found && found.parent) { N.editRemove(doc, picked); setPicked(found.parent.id); } })}>Delete</button>
          </box>
          {tree ? <Layer node={tree} depth={0} picked={picked} onPick={setPicked} /> : null}
        </box>
        <box class="previews">
          {SIZES.map((size, i) => <Preview key={i} id={i} doc={doc} component={component} size={size} picked={picked} onPick={setPicked} />)}
        </box>
        <Inspector doc={doc} tree={tree} picked={picked} component={component} steps={steps} setError={setError} error={error} />
      </box>
    </box>
  );
}

mount(<Editor />);
