// The editor's panels: the Inspector (a node's attributes, typed, bound or
// not), the Interface (a component's props, events, slots, variants,
// hosts, breakpoints, css) and Data (its hosts' fields: types and samples,
// name.host.json).
import { useState } from "kui";
import * as N from "kui:native";
import { toExpr, membersExpr, namesOf, namesText, COLOR, TYPES } from "./expr.js";

// (the last edit that failed at a field: its id and why, shown under it)
let failed = null;

// (an edit: done, else its error shown: under its field when it has one
// (id), else at the panel's top; text: the expression it read, its error's
// place marked in it)
export function attempt(setError, f, id, text) {
  try {
    f();
    setError(null);
    if (!id || (failed !== null && failed.id === id)) failed = null;
  } catch (e) {
    const message = String(e.message || e);
    if (id) {
      failed = { id, message, text };
      setError(null);
    } else setError(message);
  }
}

// an input applying its value on Enter (Ctrl+Enter in a textarea); reset
// to the model's value after each edit (its key's steps)
// (an expression with its error's place marked: the token at its line and
// column (from "line:column: why"), or its end)
function Marked({ text, message }) {
  const m = /^(\d+):(\d+):/.exec(message || "");
  if (typeof text !== "string" || m === null) return null;
  const lines = text.split("\n");
  const line = lines[Math.min(lines.length, Math.max(1, Number(m[1]))) - 1];
  const at = Math.min(line.length, Math.max(0, Number(m[2]) - 1));
  let end = at;
  while (end < line.length && !/[\s,()\[\]{}:]/.test(line[end])) end++;
  if (end === at && end < line.length) end++;
  return (
    <text class="marked">
      <span>{line.slice(0, at)}</span>
      <span class="spot">{end > at ? line.slice(at, end) : " "}</span>
      <span>{line.slice(end)}</span>
    </text>
  );
}

export function Edit({ id, value, steps, long, onApply, placeholder }) {
  const bad = failed !== null && failed.id === id;
  const props = { key: id + ":" + steps, class: (long ? "edit long" : "edit") + (bad ? " bad" : ""), defaultValue: value, placeholder,
    onSubmit: (e) => onApply(e.value) };
  return (
    <box class="members">
      {long ? <textarea {...props} /> : <input {...props} />}
      {bad ? <text class="error">{failed.message}</text> : null}
      {bad ? <Marked text={failed.text} message={failed.message} /> : null}
    </box>
  );
}

function Field({ label, children }) {
  return (
    <box class="field">
      <text class="label">{label}</text>
      {children}
    </box>
  );
}

// (what a value can be bound to: the component's props, its hosts' fields
// (from Data), a repeat's item, index and last)
export function bindables(props, hosts, repeat) {
  const out = Object.keys(props || {});
  for (const b of Object.keys(hosts || {})) for (const f of Object.keys(hosts[b])) out.push(b + "." + f);
  if (repeat) out.push("item", "index", "last");
  return out;
}

// a value: bound (a dropdown of what it can be bound to) or its own (a
// widget by its kind: text, number, a toggle, a color, an expression)
function Value({ id, text, kind, value, steps, can, onSet }) {
  const bound = kind === "ref";
  const binder = (
    <select class="bind" value={bound ? text : ""} onChange={(e) => onSet(e.value === "" ? (bound ? "\"\"" : text) : e.value)}>
      <option value="">value</option>
      {can.map((b) => <option key={b} value={b}>{"= " + b}</option>)}
    </select>
  );
  let widget;
  if (bound) widget = null;
  else if (kind === "string" && COLOR.test(value)) {
    widget = (
      <box class="row">
        <box class="swatch" style={{ background: value }} />
        <Edit id={id} value={value} steps={steps} onApply={(v) => onSet(toExpr(v))} />
      </box>
    );
  } else if (kind === "string") widget = <Edit id={id} value={value} steps={steps} onApply={(v) => onSet(toExpr(v))} />;
  else if (kind === "number") widget = <Edit id={id} value={text} steps={steps} onApply={(v) => onSet(isNaN(Number(v)) ? v : String(Number(v)))} />;
  else if (kind === "bool") widget = <button class={value ? "tool on" : "tool"} onClick={() => onSet(value ? "false" : "true")}>{value ? "true" : "false"}</button>;
  else widget = <Edit id={id} value={text} steps={steps} onApply={onSet} />;
  return (
    <box class="value">
      {widget}
      {binder}
    </box>
  );
}

// (whether a node, or one above it, repeats: its item, index and last bound)
function repeats(path) {
  return path.some((n) => n.attrs && n.attrs.some((a) => a[0] === "each"));
}

export function Inspector({ doc, node, path, steps, can, onBind, setError, error }) {
  const [member, setMember] = useState("");
  if (node === null) return <text class="label">Pick a node in Layers or a preview.</text>;
  // (an attribute set; its error under its field)
  const set = (name, expr, id) => attempt(setError, () => N.editSetAttr(doc, node.id, name, expr), id || node.id + ":" + name, expr);
  const canHere = can(repeats(path));
  return (
    <box class="section">
      {error ? <text class="error">{error}</text> : null}
      <text class="title">{node.kind === "element" ? "<" + node.tag + ">" : node.kind}</text>
      {node.kind === "element"
        ? node.attrs.map(([name, text, kind, value, members]) => (
          <Field key={node.id + ":" + name} label={name}>
            {kind === "object" ? (
              <box class="members">
                {members.map(([k, t], i) => (
                  <box key={k} class="row">
                    <text class="key">{k}</text>
                    <Edit id={node.id + ":" + name + ":" + k} value={t} steps={steps}
                      onApply={(v) => set(name, membersExpr(v.trim() === "" ? members.filter((_, j) => j !== i).map((m) => [m[0], m[1]])
                        : members.map((m, j) => [m[0], j === i ? v : m[1]])), node.id + ":" + name + ":" + k)} />
                  </box>
                ))}
                <Edit id={node.id + ":" + name + ":+"} value="" steps={steps} placeholder="key: value (Enter)"
                  onApply={(v) => {
                    const at = v.indexOf(":");
                    if (at > 0) set(name, membersExpr([...members.map((m) => [m[0], m[1]]), [v.slice(0, at).trim(), v.slice(at + 1).trim()]]));
                  }} />
              </box>
            ) : (
              <Value id={node.id + ":" + name} text={text} kind={kind} value={value} steps={steps} can={canHere}
                onSet={(expr) => { set(name, expr); if (canHere.includes(expr) && expr.includes(".")) onBind(expr.split(".")[0]); }} />
            )}
            <button class="tool small" onClick={() => set(name, null)}>remove</button>
          </Field>
        ))
        : null}
      {node.kind === "element" && path.length > 1 ? (
        <Field label="anchors (in an anchor parent: pin, or stretch)">
          <Anchors node={node} set={set} />
        </Field>
      ) : null}
      {node.kind === "element" ? (
        <Field label="new attribute (name: value)">
          <Edit id={"new:" + node.id} value="" steps={steps} placeholder="gap: 8"
            onApply={(v) => {
              const at = v.indexOf(":");
              const name = (at > 0 ? v.slice(0, at) : v).trim();
              if (name !== "") set(name, at > 0 && v.slice(at + 1).trim() !== "" ? v.slice(at + 1).trim() : "\"\"", "new:" + node.id);
            }} />
        </Field>
      ) : null}
      {node.kind === "text" ? (
        <Field label="text">
          <Edit id={"text:" + node.id} value={node.text} steps={steps} onApply={(v) => attempt(setError, () => N.editSetText(doc, node.id, v), "text:" + node.id)} />
        </Field>
      ) : null}
      {node.kind === "expr" ? (
        <Field label="expression">
          <Value id={"expr:" + node.id} text={node.text} kind={/^"/.test(node.text) ? "string" : "call"} value={node.text} steps={steps} can={canHere}
            onSet={(expr) => attempt(setError, () => N.editSetText(doc, node.id, expr), "expr:" + node.id, expr)} />
        </Field>
      ) : null}
    </box>
  );
}

// a node's style with members set ({ width: "120" }: their expressions; a
// member "" taken out): its new style's expression
export function styleWith(node, set) {
  const style = node.attrs.find((a) => a[0] === "style");
  const members = style && style[2] === "object" ? style[4].map((m) => [m[0], m[1]]) : [];
  for (const k of Object.keys(set)) {
    const at = members.findIndex((m) => m[0] === k);
    if (set[k] === "") { if (at >= 0) members.splice(at, 1); }
    else if (at >= 0) members[at][1] = set[k];
    else members.push([k, set[k]]);
  }
  return membersExpr(members);
}

// anchor presets (in an anchor parent): pinned to one of its nine points
// (its anchors and pivot there), or stretched over it
const PINS = [[0, 0], [0.5, 0], [1, 0], [0, 0.5], [0.5, 0.5], [1, 0.5], [0, 1], [0.5, 1], [1, 1]];

function Anchors({ node, set }) {
  const pin = (x, y) => set("style", styleWith(node, { anchorMin: JSON.stringify(x + " " + y), anchorMax: JSON.stringify(x + " " + y),
    pivot: JSON.stringify(x + " " + y), offsetMax: "" }));
  return (
    <box class="pins">
      {[0, 1, 2].map((r) => (
        <box key={r} class="row">
          {PINS.slice(r * 3, r * 3 + 3).map(([x, y]) => <button key={x + "," + y} class="tool pin" onClick={() => pin(x, y)}>{"+"}</button>)}
        </box>
      ))}
      <button class="tool small" onClick={() => set("style", styleWith(node, { anchorMin: "\"0 0\"", anchorMax: "\"1 1\"", pivot: "\"0.5 0.5\"",
        offsetMin: "\"0 0\"", offsetMax: "\"0 0\"" }))}>stretch</button>
    </box>
  );
}

// rows of a part: each its name and what it has, a new one, removing one
function Rows({ id, rows, steps, columns, onChange }) {
  return (
    <box class="members">
      {rows.map((row, i) => (
        <box key={i} class="row">
          {columns.map((c, k) => (
            <Edit key={k} id={id + ":" + i + ":" + k} value={row[k]} steps={steps} placeholder={c}
              onApply={(v) => onChange(rows.map((r, j) => (j === i ? r.map((x, m) => (m === k ? v : x)) : r)))} />
          ))}
          <button class="tool small" onClick={() => onChange(rows.filter((_, j) => j !== i))}>x</button>
        </box>
      ))}
      <button class="tool small" onClick={() => onChange([...rows, columns.map((c, k) => (k === 0 ? "new" + (rows.length + 1) : c === "type" ? "string" : ""))])}>+</button>
    </box>
  );
}

export function Interface({ doc, component, steps, setError }) {
  const c = Math.max(0, N.editComponents(doc).indexOf(component));
  const part = (p) => N.editPartValue(doc, c, p);
  const set = (p, text) => attempt(setError, () => N.editSetPart(doc, c, p, text));
  const props = part("props") || {};
  const propRows = Object.keys(props).map((k) => [k, props[k].type, props[k].sample === undefined ? "" : toExpr(props[k].sample)]);
  const events = part("events") || {};
  const eventRows = Object.keys(events).map((k) => [k, namesText(events[k])]);
  const variants = part("variants") || {};
  const variantRows = Object.keys(variants).map((k) => [k, variants[k]]);
  const bps = part("breakpoints") || {};
  const bpRows = Object.keys(bps).map((k) => [k, bps[k]]);
  const objectText = (rows, f) => (rows.length === 0 ? "" : "{ " + rows.map((r) => r[0] + ": " + f(r)).join(", ") + " }");
  return (
    <box class="section">
      <Field label={"props (name, type: " + TYPES.join(" ") + ", sample)"}>
        <Rows id="props" rows={propRows} steps={steps} columns={["name", "type", "sample"]}
          onChange={(rows) => set("props", objectText(rows, (r) => "{ type: " + JSON.stringify(r[1]) + (r[2].trim() !== "" ? ", sample: " + r[2] : "") + " }"))} />
      </Field>
      <Field label="events (name, its arguments' types)">
        <Rows id="events" rows={eventRows} steps={steps} columns={["name", "number, string"]}
          onChange={(rows) => set("events", objectText(rows, (r) => toExpr(namesOf(r[1]))))} />
      </Field>
      <Field label="slots">
        <Edit id="slots" value={namesText(part("slots"))} steps={steps} placeholder="map, footer"
          onApply={(v) => set("slots", namesOf(v).length > 0 ? toExpr(namesOf(v)) : "")} />
      </Field>
      <Field label="variants (name, the prop choosing it)">
        <Rows id="variants" rows={variantRows} steps={steps} columns={["name", "prop"]}
          onChange={(rows) => set("variants", objectText(rows, (r) => JSON.stringify(r[1])))} />
      </Field>
      <Field label="hosts (useHost bindings read)">
        <Edit id="hosts" value={namesText(part("hosts"))} steps={steps} placeholder="player"
          onApply={(v) => set("hosts", namesOf(v).length > 0 ? toExpr(namesOf(v)) : "")} />
      </Field>
      <Field label="breakpoints (name, condition: width < 600, window.width >= 1200)">
        <Rows id="breakpoints" rows={bpRows} steps={steps} columns={["name", "width < 600"]}
          onChange={(rows) => set("breakpoints", objectText(rows, (r) => JSON.stringify(r[1])))} />
      </Field>
      <Field label="css (Ctrl+Enter)">
        <Edit id="css" value={part("css") || ""} steps={steps} long onApply={(v) => set("css", v)} />
      </Field>
    </box>
  );
}

// the hosts' fields (name.host.json: { binding: { field: { type, sample } } })
export function Data({ hosts, setHosts, steps }) {
  const [adding, setAdding] = useState(0);
  return (
    <box class="section">
      {Object.keys(hosts).map((b) => (
        <Field key={b} label={b}>
          <Rows id={"host:" + b} rows={Object.keys(hosts[b]).map((f) => [f, hosts[b][f].type, toExpr(hosts[b][f].sample)])}
            steps={steps + adding} columns={["field", "type", "sample"]}
            onChange={(rows) => {
              const fields = {};
              for (const r of rows) {
                // (a sample as the layout's expressions read it; else text)
                let sample = null;
                try { sample = N.editValue(r[2]); } catch (e) { sample = r[2]; }
                fields[r[0]] = { type: r[1], sample };
              }
              setHosts({ ...hosts, [b]: fields });
              setAdding(adding + 1);
            }} />
        </Field>
      ))}
      <Edit id="host:new" value="" steps={steps + adding} placeholder="a binding's name (Enter)"
        onApply={(v) => { if (v.trim() !== "") { setHosts({ ...hosts, [v.trim()]: {} }); setAdding(adding + 1); } }} />
    </box>
  );
}
