// kuijs's runtime: React's shape on kui's immediate API. Embedded in
// kuijs.h (tools/kuijs/embed.py) as the module "kui"; "kui:native" is C's.
//
// Each frame the mounted element renders again, top to bottom, into kui:
// elements (kui's tags) are made or matched by kui (by place among their
// siblings, or key), components run with their hooks, and handlers see
// what kui's last update had (a click, a drag) as they render.
import * as N from "kui:native";

export const Fragment = Symbol("kui.Fragment");

export function h(type, props, ...children) {
  return { type, props: props === null || props === undefined ? {} : props, children };
}

// (the JSX transform's names for them)
globalThis.__jsx = h;
globalThis.__jsxFragment = Fragment;

/* ---- hooks ---- */

// instances by kui's id for them: their hooks; those rendered this frame
const instances = new Map();
let seen = new Set();
let current = null;
let effects = [];
const contexts = new Map();

function slot() {
  if (current === null) throw new Error("hooks are called in a component, as it renders");
  const hooks = current.hooks;
  const i = current.index++;
  if (i >= hooks.length) hooks.push({});
  return hooks[i];
}

export function useState(initial) {
  const s = slot();
  if (!("value" in s)) {
    s.value = typeof initial === "function" ? initial() : initial;
    s.set = (next) => {
      s.value = typeof next === "function" ? next(s.value) : next;
    };
  }
  return [s.value, s.set];
}

export function useReducer(reducer, initial) {
  const s = slot();
  if (!("value" in s)) {
    s.value = initial;
    s.dispatch = (action) => {
      s.value = s.reducer(s.value, action);
    };
  }
  s.reducer = reducer;
  return [s.value, s.dispatch];
}

export function useRef(initial) {
  const s = slot();
  if (!("ref" in s)) s.ref = { current: initial === undefined ? null : initial };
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
  return stack !== undefined && stack.length > 0 ? stack[stack.length - 1] : context.value;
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

function styleText(style) {
  if (typeof style === "string") return style;
  let text = "";
  for (const name in style) {
    const value = style[name];
    if (value === undefined || value === null || value === false) continue;
    text += kebab(name) + ": " + (typeof value === "number" ? value + "px" : value) + "; ";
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

// spans: parts of a text's text in their own styles (rich text)
const SPANS = new Set(["span", "b", "strong", "i", "em", "u", "s"]);

function element(node) {
  const { type, props } = node;
  const children = flatten(node.children.length > 0 ? node.children : props.children !== undefined ? [props.children] : [], []);
  const key = keyOf(props);
  const classes = classText(props.class !== undefined ? props.class : props.className);
  // text (buttons and spans of text) a leaf with its text; else children
  // inside: a text's (or span's) text in spans of their own
  const holds = type === "text" || type === "button" || SPANS.has(type);
  const text = holds && children.length > 0 && children.every(isText);
  const rich = !text && children.length > 0 && (type === "text" || SPANS.has(type));
  let el;
  if (text) {
    el = N.leaf(type, key, classes);
    N.setText(el, children.join(""));
  } else el = children.length > 0 ? N.open(type, key, classes) : N.leaf(type, key, classes);
  if (props.style !== undefined) N.setStyle(el, styleText(props.style));
  if (props.id !== undefined) N.setId(el, String(props.id));
  if (props.disabled !== undefined) N.setDisabled(el, !!props.disabled);
  if (props.draggable !== undefined || props.onDrag !== undefined) N.setDraggable(el, props.draggable !== undefined ? !!props.draggable : true);
  if (type === "input" || type === "textarea") input(el, props);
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
  if (instance === undefined) instances.set(id, (instance = { hooks: [] }));
  seen.add(id);
  const outer = current;
  current = { hooks: instance.hooks, index: 0 };
  try {
    const out = type(all);
    current = outer;
    render(out);
  } finally {
    current = outer;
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
  if (root === null) return;
  seen = new Set();
  effects = [];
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

/* ---- kui's own ---- */

// an element's box (from the last update): { x, y, width, height }
export const bounds = N.bounds;
// style rules (kui's CSS-like text)
export const addRules = N.addRules;
// elements mid-transition
export const animating = N.animating;
