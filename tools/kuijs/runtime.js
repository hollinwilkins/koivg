// kuijs's runtime: React's shape on kui's immediate API. Embedded in
// kuijs.h (tools/kuijs/embed.py) as the module "kui"; "kui:native" is C's.
//
// Each frame the mounted element renders again, top to bottom, into kui:
// elements (kui's tags) are made or matched by kui (by place among their
// siblings, or key), components run with their hooks, and handlers see
// what kui's last update had (a click, a drag) as they render. A component
// whose render can't have changed isn't run: its elements kept as kui has
// them (kui_component_keep). That's one whose props are as last frame's
// (compared by value: objects and arrays by their contents, functions by
// their code and what they close over), whose state (and its components'
// inside it) wasn't set, whose reads (hosts' fields, data, time, keys,
// bounds, context) give what they gave, and in whose elements nothing
// happened in kui's last update.
import * as N from "kui:native";
import * as koivg from "koivg";

export const Fragment = Symbol("kui.Fragment");

export function h(type, props, ...children) {
  return { type, props: props === null || props === undefined ? {} : props, children };
}

// (the JSX transform's names for them)
globalThis.__jsx = h;
globalThis.__jsxFragment = Fragment;

/* ---- hooks ---- */

// instances by kui's id for them: { hooks, type, props (its last render's
// or keep's), parent (its component's id; 0 none), stale (its state, or a
// component's inside it, set since it rendered), rec (its last render's
// record) }; those rendered (or kept) this frame
const instances = new Map();
let seen = new Set();
let current = null;
// the component whose output's rendering (its children's parent: a state
// set in one renders it again, and the components it's in)
let owner = 0;
let effects = [];
const contexts = new Map();

// A render's record, for a frame that keeps it: its components' records
// (kids), painters ([el, entry, ...]), reads ([read, value, ...]: read
// again to compare), context reads ([context, index in its providers,
// value, ...]), the context providers' depths as it began (base), and
// whether it called what isn't tracked (the layout editor's natives:
// rendered every frame)
let rec = null;
function record() {
  return { kids: [], paints: [], reads: [], contexts: [], base: null, untracked: false };
}

// a value read for what renders (a host's field, the data, the time): its
// record's, to read again
function track(read) {
  const v = read();
  if (rec !== null) rec.reads.push(read, v);
  return v;
}

// an event's count read (0: none): any but none as if changed, the same
// count twice not the same event
function trackEvent(read) {
  const v = read();
  if (rec !== null) rec.reads.push(() => (read() === 0 ? 0 : Symbol()), v === 0 ? 0 : Symbol());
  return v;
}

// (its state set: it and the components it's in render again)
function stale(id) {
  for (let i = instances.get(id); i !== undefined && !i.stale; i = instances.get(i.parent)) i.stale = true;
}

// this frame's components: rendered, kept
let rendered = 0, keptN = 0;
// (KUIJS_RENDER_ALL: none kept)
const keeping = N.keeping();

function slot() {
  if (current === null) throw new Error("hooks are called in a component, as it renders");
  const hooks = current.hooks;
  const i = current.index++;
  if (i >= hooks.length) hooks.push({ owner: current.id });
  return hooks[i];
}

export function useState(initial) {
  const s = slot();
  if (!("value" in s)) {
    s.value = typeof initial === "function" ? initial() : initial;
    s.set = (next) => {
      const v = typeof next === "function" ? next(s.value) : next;
      if (Object.is(v, s.value)) return;
      s.value = v;
      stale(s.owner);
    };
  }
  return [s.value, s.set];
}

export function useReducer(reducer, initial) {
  const s = slot();
  if (!("value" in s)) {
    s.value = initial;
    s.dispatch = (action) => {
      const v = s.reducer(s.value, action);
      if (Object.is(v, s.value)) return;
      s.value = v;
      stale(s.owner);
    };
  }
  s.reducer = reducer;
  return [s.value, s.dispatch];
}

// (its current read as it renders: what renders again when it changes)
export function useRef(initial) {
  const s = slot();
  if (!("ref" in s)) {
    let value = initial === undefined ? null : initial;
    const read = () => value;
    s.ref = Object.defineProperty({}, "current", {
      get: () => track(read),
      set: (v) => {
        value = v;
      },
    });
  }
  return s.ref;
}

function changed(a, b) {
  if (a === undefined || b === undefined || a.length !== b.length) return true;
  for (let i = 0; i < a.length; i++) if (!Object.is(a[i], b[i])) return true;
  return false;
}

export function useMemo(make, deps) {
  const s = slot();
  if (!("value" in s) || changed(s.deps, deps)) {
    s.value = make();
    s.deps = deps;
  }
  return s.value;
}

export function useCallback(fn, deps) {
  return useMemo(() => fn, deps);
}

// run after the frame's render; its cleanup before it runs again, and when
// its component is gone
export function useEffect(effect, deps) {
  const s = slot();
  if (!("deps" in s) || changed(s.deps, deps)) {
    s.deps = deps;
    effects.push(s);
    s.effect = effect;
  }
}

export function createContext(value) {
  const context = { value };
  context.Provider = function Provider(props) {
    return props.children;
  };
  context.Provider.context = context;
  return context;
}

export function useContext(context) {
  const stack = contexts.get(context);
  const n = stack !== undefined ? stack.length : 0;
  const value = n > 0 ? stack[n - 1] : context.value;
  if (rec !== null) rec.contexts.push(context, n - 1, value);
  return value;
}

// the context providers' depths now
const NO_DEPTHS = new Map();
function depths() {
  if (contexts.size === 0) return NO_DEPTHS;
  const m = new Map();
  for (const [c, stack] of contexts) m.set(c, stack.length);
  return m;
}

/* ---- what can't have changed ---- */

// (how deep props are compared: past it, unequal)
const DEPTH = 48;

// a and b the same as props go: by value for plain objects and arrays (JSX
// elements among them), functions by their code and captures
function same(a, b, d) {
  if (Object.is(a, b)) return true;
  if (typeof a !== typeof b || a === null || b === null || d <= 0) return false;
  if (typeof a === "function") {
    const r = N.sameClosure(a, b);
    if (r === true || r === false) return r;
    for (let i = 0; i < r.length; i += 2) if (!same(r[i], r[i + 1], d - 1)) return false;
    return true;
  }
  if (typeof a !== "object") return false;
  if (Array.isArray(a)) {
    if (!Array.isArray(b) || a.length !== b.length) return false;
    for (let i = 0; i < a.length; i++) if (!same(a[i], b[i], d - 1)) return false;
    return true;
  }
  const pa = Object.getPrototypeOf(a);
  if ((pa !== Object.prototype && pa !== null) || Object.getPrototypeOf(b) !== pa) return false;
  let n = 0;
  for (const k in a) {
    if (!(k in b) || !same(a[k], b[k], d - 1)) return false;
    n++;
  }
  for (const k in b) n--;
  return n === 0;
}

// an instance's last render as this one would be: its props the same, its
// subtree's reads reading the same, its contexts (those given from
// outside it) the same
function unchanged(instance, props) {
  if (!same(instance.props, props, DEPTH)) return false;
  const base = instance.rec.base;
  const todo = [instance.rec];
  while (todo.length > 0) {
    const r = todo.pop();
    if (r.untracked) return false;
    const reads = r.reads;
    for (let i = 0; i < reads.length; i += 2) if (!same(reads[i](), reads[i + 1], DEPTH)) return false;
    const cs = r.contexts;
    for (let i = 0; i < cs.length; i += 3) {
      const context = cs[i], at = cs[i + 1];
      const stack = contexts.get(context);
      const n = stack !== undefined ? stack.length : 0;
      if (n !== (base.get(context) || 0)) return false;
      if (at >= 0 && at < n && !same(stack[at], cs[i + 2], DEPTH)) return false;
    }
    for (const k of r.kids) todo.push(k);
  }
  return true;
}

// a kept instance's: its components seen, its painters painting
function keep(r) {
  const todo = [r];
  while (todo.length > 0) {
    const k = todo.pop();
    for (let i = 0; i < k.paints.length; i += 2) {
      N.paintKeep(k.paints[i]);
      paints.set(k.paints[i], k.paints[i + 1]);
    }
    for (const kid of k.kids) {
      seen.add(kid.id);
      todo.push(kid);
    }
  }
}

/* ---- rendering ---- */

// an element's or component's key for kui (strings and numbers)
function keyOf(props) {
  const key = props.key;
  if (key === undefined || key === null) return null;
  return key;
}

function kebab(name) {
  return name.replace(/[A-Z]/g, (c) => "-" + c.toLowerCase());
}

// (numbers that aren't lengths: as they are, not px)
const UNITLESS = new Set(["flex", "flexGrow", "flexShrink", "order", "opacity", "fontWeight", "zIndex", "aspectRatio",
  "gridColumn", "gridRow", "gridArea"]);

function styleText(style) {
  if (typeof style === "string") return style;
  let text = "";
  for (const name in style) {
    const value = style[name];
    if (value === undefined || value === null || value === false) continue;
    text += kebab(name) + ": " + (typeof value === "number" && !UNITLESS.has(name) ? value + "px" : value) + "; ";
  }
  return text;
}

function classText(cls) {
  if (cls === undefined || cls === null || cls === false) return null;
  if (Array.isArray(cls)) return cls.filter((c) => c).join(" ");
  if (typeof cls === "object") return Object.keys(cls).filter((c) => cls[c]).join(" ");
  return String(cls);
}

function isText(child) {
  return typeof child === "string" || typeof child === "number";
}

function flatten(children, out) {
  for (const child of children) {
    if (Array.isArray(child)) flatten(child, out);
    else if (child !== null && child !== undefined && child !== false && child !== true) out.push(child);
  }
  return out;
}

// events kui's last update had: kui's (layz's) event kinds' bits
const PRESS = 1 << 0, RELEASE = 1 << 1, ENTER = 1 << 4, LEAVE = 1 << 5, FOCUS = 1 << 11, BLUR = 1 << 12;

function events(el, props) {
  if (props.onClick !== undefined) {
    const clicks = N.clicked(el);
    if (clicks > 0) props.onClick({ type: "click", target: el, clicks });
  }
  if (props.onDrag !== undefined) {
    const d = N.dragged(el);
    if (d !== null) props.onDrag({ type: "drag", target: el, dx: d[0], dy: d[1] });
  }
  const happened = N.happened(el);
  if (happened === 0) return;
  const fire = (bit, name, type) => {
    if ((happened & bit) !== 0 && props[name] !== undefined) props[name]({ type, target: el });
  };
  fire(PRESS, "onMouseDown", "mousedown");
  fire(RELEASE, "onMouseUp", "mouseup");
  fire(ENTER, "onMouseEnter", "mouseenter");
  fire(LEAVE, "onMouseLeave", "mouseleave");
  fire(FOCUS, "onFocus", "focus");
  fire(BLUR, "onBlur", "blur");
}

// inputs given their default value, and focused (autoFocus), already
const started = new Set();

// an input's or textarea's value (controlled: the app's, unless the user
// just edited it) and events: changed, submitted (Enter; a textarea's with
// Control or Super)
function input(el, props) {
  const fresh = !started.has(el);
  if (fresh) started.add(el);
  const changed = N.changed(el);
  if (props.value !== undefined && props.value !== null) {
    if (!changed) N.setValue(el, String(props.value));
  } else if (fresh && props.defaultValue !== undefined) N.setValue(el, String(props.defaultValue));
  if (props.placeholder !== undefined) N.setPlaceholder(el, String(props.placeholder));
  if (fresh && props.autoFocus) N.focus(el);
  if (changed && props.onChange !== undefined) props.onChange({ type: "change", target: el, value: N.getValue(el) });
  if (N.submitted(el) && props.onSubmit !== undefined) props.onSubmit({ type: "submit", target: el, value: N.getValue(el) });
}

// <sprite>'s and <bar>'s attributes (kui_set_attr's)
const SPRITE_ATTRS = ["set", "name", "animation", "speed", "playing", "track", "fill", "value"];

// a sprite's src: "set/sprite", "set", or { set, sprite } (an engine's
// sprite as its data has it), as kui's "set/sprite"
function spriteSrc(src) {
  if (src !== null && typeof src === "object") return src.sprite != null ? `${src.set}/${src.sprite}` : String(src.set);
  return String(src);
}

// spans: parts of a text's text in their own styles (rich text)
const SPANS = new Set(["span", "b", "strong", "i", "em", "u", "s"]);

function element(node) {
  const { type, props } = node;
  const children = flatten(node.children.length > 0 ? node.children : props.children !== undefined ? [props.children] : [], []);
  const key = keyOf(props);
  const classes = classText(props.class !== undefined ? props.class : props.className);
  // text (buttons and spans of text) a leaf with its text; else children
  // inside: a text's (or span's) text in spans of their own
  const holds = type === "text" || type === "button" || type === "option" || SPANS.has(type);
  const text = holds && children.length > 0 && children.every(isText);
  const rich = !text && children.length > 0 && (type === "text" || SPANS.has(type));
  let el;
  if (text) {
    el = N.leaf(type, key, classes);
    N.setText(el, children.join(""));
  } else el = children.length > 0 ? N.open(type, key, classes) : N.leaf(type, key, classes);
  if (props.style !== undefined) N.setStyle(el, styleText(props.style));
  if (props.id !== undefined) N.setId(el, String(props.id));
  // (a painter: JS's, a tag's or its paint prop's; else C's by name, and
  // data for it: a string, else as JSON)
  const tag = tags.get(type);
  const paint = tag !== undefined ? tag.paint : props.paint;
  if (typeof paint === "function") {
    N.setJsPaint(el);
    const entry = { paint, props, onHit: tag !== undefined ? tag.onHit : undefined };
    paints.set(el, entry);
    if (rec !== null) rec.paints.push(el, entry);
  } else if (props.paint !== undefined || type === "canvas") N.setPaint(el, props.paint != null ? String(props.paint) : "");
  if (props.data !== undefined || type === "canvas") {
    const d = props.data;
    N.setData(el, d == null ? null : typeof d === "string" ? d : JSON.stringify(d));
  }
  // (a sprite's and a bar's attributes: kui's)
  if (type === "sprite" || type === "bar") {
    for (const a of SPRITE_ATTRS) if (props[a] !== undefined && props[a] !== null) N.setAttr(el, a, String(props[a]));
    if (type === "sprite" && props.src !== undefined && props.src !== null) N.setAttr(el, "src", spriteSrc(props.src));
  }
  // (breakpoints: kui's size classes, "name: width < 600; ...")
  if (props.sizeClasses !== undefined) N.setSizeClasses(el, props.sizeClasses == null ? "" : String(props.sizeClasses));
  if (props.disabled !== undefined) N.setDisabled(el, !!props.disabled);
  if (props.draggable !== undefined || props.onDrag !== undefined) N.setDraggable(el, props.draggable !== undefined ? !!props.draggable : true);
  else if (tag !== undefined && tag.draggable) N.setDraggable(el, true);
  if (type === "input" || type === "textarea" || type === "select") input(el, props);
  else if (type === "option" && props.value !== undefined) N.setValue(el, String(props.value));
  else if (props.autoFocus && !started.has(el)) {
    started.add(el);
    N.focus(el);
  }
  if (props.ref !== undefined && props.ref !== null) {
    if (typeof props.ref === "function") props.ref(el);
    else props.ref.current = el;
  }
  events(el, props);
  if (!text && children.length > 0) {
    for (const child of children) {
      if (rich && isText(child)) N.setText(N.leaf("span", null, null), String(child));
      else render(child);
    }
    N.close();
  }
}

function component(node) {
  const { type, props } = node;
  const all = node.children.length > 0 ? { ...props, children: node.children.length === 1 ? node.children[0] : node.children } : props;
  // a context's provider: its value for what's rendered inside it
  const context = type.context;
  if (context !== undefined) {
    let stack = contexts.get(context);
    if (stack === undefined) contexts.set(context, (stack = []));
    stack.push(all.value);
    try {
      render(all.children);
    } finally {
      stack.pop();
    }
    return;
  }
  const id = N.componentBegin(type.name || "component", keyOf(props));
  let instance = instances.get(id);
  if (instance === undefined) instances.set(id, (instance = { hooks: [], type, props: null, parent: 0, stale: false, rec: null }));
  seen.add(id);
  instance.parent = owner;
  const outer = current, outerRec = rec, outerOwner = owner;
  try {
    // (its render as it was: its elements kept)
    if (keeping && instance.rec !== null && !instance.stale && instance.type === type && unchanged(instance, all) && N.componentKeep()) {
      keep(instance.rec);
      instance.props = all;
      if (outerRec !== null) outerRec.kids.push(instance.rec);
      keptN++;
      return;
    }
    rendered++;
    instance.type = type;
    instance.stale = false;
    instance.rec = null;
    const r = record();
    r.id = id;
    r.base = depths();
    rec = r;
    current = { hooks: instance.hooks, index: 0, id };
    const calls = N.untracked();
    const out = type(all);
    current = outer;
    r.untracked = N.untracked() !== calls;
    owner = id;
    render(out);
    instance.rec = r;
    instance.props = all;
    if (outerRec !== null) outerRec.kids.push(r);
  } finally {
    current = outer;
    rec = outerRec;
    owner = outerOwner;
    N.componentEnd();
  }
}

export function render(node) {
  if (node === null || node === undefined || node === false || node === true) return;
  if (Array.isArray(node)) {
    for (const child of node) render(child);
    return;
  }
  if (isText(node)) {
    N.text(null, null, String(node));
    return;
  }
  if (node.type === Fragment) {
    render(node.children);
    return;
  }
  if (typeof node.type === "function") component(node);
  else if (typeof node.type === "string") element(node);
  else throw new Error("not an element: " + String(node.type));
}

/* ---- the frame ---- */

let root = null;

// what renders each frame (kuijs_frame)
export function mount(node) {
  root = node;
}

function cleanup(instance) {
  for (const s of instance.hooks) {
    if (typeof s.cleanup === "function") {
      try {
        s.cleanup();
      } catch (e) {
        console.error(e);
      }
    }
  }
}

globalThis.__kuiFrame = function frame() {
  paints = new Map();
  if (root === null) return;
  seen = new Set();
  effects = [];
  rendered = 0;
  keptN = 0;
  N.begin();
  try {
    render(root);
  } finally {
    N.end();
    current = null;
    contexts.clear();
  }
  // gone: their effects cleaned up
  for (const [id, instance] of instances) {
    if (!seen.has(id)) {
      cleanup(instance);
      instances.delete(id);
    }
  }
  for (const s of effects) {
    if (typeof s.cleanup === "function") s.cleanup();
    const out = s.effect();
    s.cleanup = typeof out === "function" ? out : undefined;
  }
};

/* ---- the host's state ---- */

// names to use other bindings for, inside its Provider: { scene: "scene2" }
export const HostContext = createContext({});

// each binding's view (by name), and its sets this frame (by its index)
const hosts = new Map();
const pending = new Map();

function hostOf(name) {
  let view = hosts.get(name);
  if (view !== undefined) return view;
  const index = N.hostIndex(name);
  if (index < 0) {
    if (jsonHosts[name] !== undefined) return jsonHostOf(name);
    throw new Error(`no host state named "${name}" (kuijs_bind, kuijs_host_json)`);
  }
  const fields = N.hostFields(index);
  view = {};
  fields.forEach((field, i) => {
    const read = () => N.hostRead(index, i);
    Object.defineProperty(view, field, { get: () => track(read), enumerable: true });
  });
  Object.defineProperty(view, "set", {
    value(changes) {
      let sets = pending.get(index);
      if (sets === undefined) pending.set(index, (sets = new Map()));
      if (typeof changes === "function") {
        const now = {};
        fields.forEach((field, i) => {
          now[field] = sets.has(i) ? sets.get(i) : N.hostRead(index, i);
        });
        changes = changes(now);
      }
      for (const field in changes) {
        const i = fields.indexOf(field);
        if (i < 0) throw new Error(`host state "${name}" has no field "${field}"`);
        sets.set(i, changes[field]);
      }
    },
  });
  hosts.set(name, Object.freeze(view));
  return view;
}

// JSON hosts (kuijs_host_json: an engine's objects): their values by name,
// their sets this frame, and the sets the program takes (kuijs_host_sets)
// (the tables may be the program's already: pushed before the app ran)
const jsonHosts = (globalThis.__kuiJsonHosts || (globalThis.__kuiJsonHosts = {}));
const jsonPending = new Map();
const jsonSets = (globalThis.__kuiJsonSets || (globalThis.__kuiJsonSets = {}));

// a JSON host's view: its value's fields as they are now (it's replaced
// whole as the program pushes it), and set as any host's
function jsonHostOf(name) {
  const value = () => {
    const v = jsonHosts[name];
    return v !== null && typeof v === "object" ? v : {};
  };
  const set = (changes) => {
    let sets = jsonPending.get(name);
    if (sets === undefined) jsonPending.set(name, (sets = {}));
    if (typeof changes === "function") changes = changes({ ...value(), ...sets });
    Object.assign(sets, changes);
  };
  const view = new Proxy({}, {
    get: (_, k) => (k === "set" ? set : track(() => value()[k])),
    has: (_, k) => k === "set" || k in value(),
    ownKeys: () => Object.keys(value()),
    getOwnPropertyDescriptor: (_, k) =>
      typeof k === "string" && k in value() ? { value: value()[k], enumerable: true, configurable: true, writable: false } : undefined,
    set: () => false,
  });
  hosts.set(name, view);
  return view;
}

// the host's state bound as name (kuijs_bind): read as the frame began; set
// at its end
export function useHost(name) {
  const names = useContext(HostContext);
  return hostOf(names[name] !== undefined ? names[name] : name);
}

// a layout file's (.kui.jsx) component: built by kuilayout.h's runtime as
// it renders; its host bindings this one's (useHost), its events its
// props' on... handlers, its slots its children with slot="name"
export function __layout(doc, name) {
  const f = function (props) {
    const names = useContext(HostContext);
    const host = (n) => hostOf(names[n] !== undefined ? names[n] : n);
    const field = (path, f) => {
      const dot = path.indexOf(".");
      return f(host(path.slice(0, dot)), path.slice(dot + 1));
    };
    const data = useData();
    N.layout(doc, name, props, {
      // (data.x: the app's data's (useData); else a host's field)
      host: (path) => (path.startsWith("data.") ? path.slice(5).split(".").reduce((v, k) => (v == null ? undefined : v[k]), data) : field(path, (h, k) => h[k])),
      set: (path, value) => field(path, (h, k) => h.set({ [k]: value })),
      event: (event, args) => {
        const handler = props["on" + event[0].toUpperCase() + event.slice(1)];
        if (typeof handler === "function") handler(...args);
        // (onEvent: every event its handler has none for, as (name, args))
        else if (typeof props.onEvent === "function") props.onEvent(event, args);
      },
      slot: (slot) => {
        const children = flatten([props.children], []);
        for (const c of children) if (c !== null && typeof c === "object" && c.props && c.props.slot === slot) render(c);
      },
    });
    return null;
  };
  Object.defineProperty(f, "name", { value: name });
  return f;
}

globalThis.__kuiHostFlush = function flush() {
  const sets = [...pending];
  pending.clear();
  for (const [index, fields] of sets) {
    for (const [i, value] of fields) N.hostWrite(index, i, value);
  }
  // (a JSON host's into its value, and kept for the program)
  for (const [name, fields] of jsonPending) {
    const v = jsonHosts[name];
    if (v !== null && typeof v === "object") Object.assign(v, fields);
    jsonSets[name] = Object.assign(jsonSets[name] || {}, fields);
  }
  jsonPending.clear();
};

// (kuijs_host_merge: fields over a JSON host's value)
globalThis.__kuiJsonMerge = function merge(name, fields) {
  const v = jsonHosts[name];
  if (v !== null && typeof v === "object" && fields !== null && typeof fields === "object") Object.assign(v, fields);
};

// events for the program (emit), as kuijs_take_events gives them
const emitted = (globalThis.__kuiEmitted || (globalThis.__kuiEmitted = []));

// an event for the program (an engine's: kuijs_take_events), its arguments JSON's
export function emit(name, ...args) {
  emitted.push([String(name), args]);
}

// (a binding bound again: its view made again)
globalThis.__kuiHostForget = function forget(name) {
  hosts.delete(name);
};

/* ---- kui's own ---- */

// an element's box (from the last update): { x, y, width, height }
/* ---- painters: koivg's calls (the module "koivg") ---- */

// canvases this frame painted, by element: { paint, props, onHit (its
// tag's) }; tags (defineTag's); each canvas's latest hit
let paints = new Map();
const tags = new Map();
const lastHits = new Map();

// A tag of its own: an element (a box: children, styles by its name, as
// "dial { width: 80px }"), painted by paint({ kvg, width, height, props,
// style, event, events, hit }), as a canvas's paint prop is:
// - kvg: the module "koivg", in its content box (width by height)
// - props: its props
// - event: the pointer's on it this frame (null none), in its box: { type,
//   x, y, dx, dy, button, clicks }, type a layz event's or "move"; events:
//   all of them
// - hit: its latest hit test's (null none)
// - style: its style as computed and shown (mid-transition): color,
//   background, borderColor (as kui's colors: [r, g, b, a]), borderWidth,
//   borderRadius, fontSize, fontWeight, fontFamily, opacity, hover, active,
//   focus, disabled
// It runs each frame after layout; it's drawn again only when its calls
// change. Draws given hit ids (kvg.setHitId(1 to 65535); setHitOnly for
// unseen ones) are hit tested at events' points as it's drawn: a hit
// ({ id: the top one's, null none; hits: [{ id, distance }]; event }) goes
// to onHit(hit, props) (options'), then its onHit prop, once, and is its
// hit prop until the next (or the pointer leaving). Hits come an update
// after the event (on koivg's GPU backends, another later). Options'
// draggable: its elements dragged (drag events), unless their draggable
// prop says not.
export function defineTag(name, paint, options) {
  if (typeof name !== "string" || typeof paint !== "function") throw new TypeError("defineTag(name, ({ kvg, width, height, props, style, event, hit }) => ...)");
  const o = options !== undefined ? options : {};
  tags.set(name, { paint, onHit: o.onHit, draggable: !!o.draggable });
}

// a CSS color as kui's rules read it ([r, g, b, a]: sRGB, as kui gives
// koivg its colors)
export function color(css) {
  const c = N.color(String(css));
  if (c === null) throw new TypeError(`not a color: ${css}`);
  return c;
}

// (kui laid out: each canvas's hits handled, then its calls recorded, at
// its size, with its events)
globalThis.__kuiPaint = function paint() {
  let error = null;
  for (const el of lastHits.keys()) if (!paints.has(el)) lastHits.delete(el);
  for (const [el, { paint, props, onHit }] of paints) {
    try {
      for (const hit of N.paintHits(el)) {
        lastHits.set(el, hit.id !== null ? hit : null);
        if (hit.id === null) continue;
        if (onHit !== undefined) onHit(hit, props);
        if (typeof props.onHit === "function") props.onHit(hit);
      }
    } catch (e) {
      if (error === null) error = e;
    }
    const [w, h] = N.paintSize(el);
    const style = N.paintStyle(el);
    const events = N.paintEvents(el);
    if (events.some((e) => e.type === "leave")) lastHits.delete(el);
    // (its event: the last that isn't a move, else the last)
    let event = null;
    for (const e of events) if (event === null || e.type !== "move" || event.type === "move") event = e;
    if (!N.paintBegin(el)) continue;
    try {
      paint({ kvg: koivg, width: w, height: h, props, style, event, events, hit: lastHits.get(el) ?? null });
    } catch (e) {
      if (error === null) error = e;
    } finally {
      N.paintEnd(el);
    }
  }
  if (error !== null) throw error;
};

// the host's data (kuijs_set_data's JSON, parsed; null: none): read as it
// renders, so new data shows at the next frame
const readData = () => (globalThis.__kuiData === undefined ? null : globalThis.__kuiData);
export function useData() {
  return track(readData);
}

// kui's clock: the seconds its updates have stepped (the host's frames'
// times), for what moves with time (an app renders each frame)
export function useTime() {
  return track(N.time);
}

// a shortcut pressed in the last update ("mod+z", "shift+mod+z", "ctrl+y",
// "escape"): mod is Ctrl or Cmd (either), the focus not in an input (its
// keys its own); how many times
const KEYS = { space: 32, escape: 256, enter: 257, tab: 258, backspace: 259, delete: 261, right: 262, left: 263, down: 264,
  up: 265, home: 268, end: 269 };
const MODS = { shift: 1, ctrl: 2, control: 2, alt: 4, option: 4, cmd: 8, super: 8, meta: 8 };
export function pressed(spec) {
  return trackEvent(() => pressedNow(spec));
}
function pressedNow(spec) {
  let mods = 0, mod = false, key = 0;
  for (const part of String(spec).toLowerCase().split("+")) {
    if (part === "mod") mod = true;
    else if (MODS[part] !== undefined) mods |= MODS[part];
    else key = KEYS[part] !== undefined ? KEYS[part] : part.toUpperCase().charCodeAt(0);
  }
  return mod ? N.pressed(key, mods | 2) + N.pressed(key, mods | 8) : N.pressed(key, mods);
}

export function bounds(el) {
  return track(() => N.bounds(el));
}

// the focus, as HTML's element.focus() and blur(): el (a ref's) given it at
// kui's next update (its keys, its :focus), or taken off it if it has it;
// focused: whether it has it (as the last update left it)
export function focus(el) {
  if (el !== null && el !== undefined) N.focus(el);
}
export function blur(el) {
  if (el === null || el === undefined || N.focused(el)) N.focus(0);
}
export function focused(el) {
  return el !== null && el !== undefined && track(() => N.focused(el));
}
// style rules (kui's CSS-like text)
export const addRules = N.addRules;
// elements mid-transition
export function animating() {
  return track(N.animating);
}

// this frame's components: run, and kept (not run: their render as it was)
export function renders() {
  return { rendered, kept: keptN };
}
