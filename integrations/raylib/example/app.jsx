// kui-raylib's panel: JSX over a raylib scene, and a pane of glass over the
// cube (its backdrop-filter picked with a <select> in the panel). Save this
// file while it runs: it's loaded again. The scene's state is C's (main.c
// binds its structs): useHost reads it, and its set changes it. Its styles
// are style.css's (main.c's).
import { useState, useHost, mount, defineTag } from "kui";

// (0xrrggbb, as the scene's color)
const COLORS = [
  { name: "orange", rgb: 0xe6783c },
  { name: "teal", rgb: 0x28b4aa },
  { name: "violet", rgb: 0x9664e6 },
  { name: "gold", rgb: 0xebbe3c },
];
const css = (rgb) => `#${rgb.toString(16).padStart(6, "0")}`;

const FILTERS = [
  { name: "None", css: "none" },
  { name: "Frosted", css: "blur(14px) saturate(1.5)" },
  { name: "Heavy blur", css: "blur(32px)" },
  { name: "Dimmed", css: "blur(10px) brightness(0.55)" },
  { name: "Grayscale", css: "blur(6px) grayscale(1)" },
  { name: "Sepia", css: "blur(4px) sepia(0.9)" },
  { name: "Inverted", css: "invert(1)" },
  { name: "Hue shift", css: "blur(8px) hue-rotate(150deg) saturate(1.6)" },
  { name: "High contrast", css: "contrast(1.8) saturate(1.8)" },
  // (koivg's own, SVG's primitives; what they leave transparent shows
  // the scene unfiltered under it)
  { name: "Dilate", css: "dilate(4px)" },
  { name: "Erode", css: "erode(3px)" },
  { name: "Sharpen", css: "blur(1px) convolve(0 -1 0 -1 5 -1 0 -1 0)" },
  { name: "Emboss", css: "grayscale(1) convolve(-2 -1 0 -1 0 1 0 1 2 bias 0.5 preserve-alpha)" },
  { name: "Edges", css: "convolve(-1 -1 -1 -1 8 -1 -1 -1 -1 preserve-alpha)" },
  { name: "Channels rotated", css: "blur(6px) color-matrix(0 0 1 0 0  1 0 0 0 0  0 1 0 0 0  0 0 0 1 0)" },
  { name: "Luminance to alpha", css: "luminance-to-alpha()" },
  { name: "Spotlight", css: "blur(4px) diffuse-lighting(spot 50% -60px 220 50% 100% 0 focus 4 cone 30deg constant 1.4)" },
  { name: "Sheen", css: "blur(8px) specular-lighting(point 75% 25% 90 shininess 20 constant 1.2)" },
];

// a tag of its own, painted with koivg's calls (the module "koivg"): the
// spin as a dial, -180 to 180°/s over its top half. It paints again each
// frame, after layout; kui draws it again only when its calls change.
// Pressed or dragged, its wedges (unseen, hit tested: an id a step) set it.
const STEPS = 25;
const valueOf = (id) => (id - 1) * 15 - 180;
defineTag("dial", ({ kvg, width: w, height: h, props: { value, rgb }, style, hit }) => {
  const stroke = 8;
  const r = Math.min(w / 2, h) - stroke;
  if (!(r > 0)) return;
  const cx = w / 2, cy = h - stroke / 2;
  const at = (v, d) => {
    const a = Math.PI * (1 - Math.min(1, Math.max(0, (v + 180) / 360)));
    return [cx + d * Math.cos(a), cy - d * Math.sin(a)];
  };
  // (its wedges, hit tested, not drawn)
  kvg.pushScope();
  kvg.setHitOnly(true);
  kvg.setFill(kvg.FILL_NON_ZERO);
  kvg.setStroke(0);
  for (let i = 0; i < STEPS; i++) {
    const v = valueOf(i + 1), R = r + stroke;
    kvg.setHitId(i + 1);
    kvg.beginPath();
    kvg.moveTo(cx, cy);
    kvg.lineTo(...at(v - 7.5, R));
    kvg.arcTo(...at(v + 7.5, R), R, R, 0, false, true);
    kvg.close();
    kvg.endPath();
  }
  kvg.popScope();
  const round = { width: stroke, startCap: kvg.CAP_ROUND, endCap: kvg.CAP_ROUND };
  kvg.setFill(kvg.FILL_NONE);
  kvg.setStroke(round);
  kvg.setStrokeColor(kvg.hex(0x3a4256));
  kvg.beginPath();
  kvg.moveTo(cx - r, cy);
  kvg.arcTo(cx, cy - r, r, r, 0, false, true);
  kvg.arcTo(cx + r, cy, r, r, 0, false, true);
  kvg.endPath();
  kvg.setStrokeColor(kvg.hex(rgb));
  kvg.beginPath();
  kvg.moveTo(cx - r, cy);
  kvg.arcTo(...at(value, r), r, r, 0, false, true);
  kvg.endPath();
  // (the step under the pointer)
  if (hit !== null && style.hover) {
    kvg.setFill(kvg.FILL_NON_ZERO);
    kvg.setStroke(0);
    kvg.setFillColor(kvg.hex(0xe8ebf2, 0.6));
    kvg.beginPath();
    kvg.moveTo(...at(valueOf(hit.id), r));
    kvg.drawCircle(stroke / 2 + 1);
    kvg.endPath();
    kvg.setFill(kvg.FILL_NONE);
  }
  kvg.setStroke({ ...round, width: 3 });
  kvg.setStrokeColor(kvg.hex(style.hover ? 0xffffff : 0xc8ccd6));
  kvg.beginPath();
  kvg.moveTo(cx, cy);
  kvg.lineTo(...at(value, 0.7 * r));
  kvg.endPath();
}, {
  draggable: true,
  onHit: (hit, props) => {
    const t = hit.event.type;
    if (t === "press" || t === "drag" || t === "tap") props.onChange?.(valueOf(hit.id));
  },
});

function Swatches() {
  const scene = useHost("scene");
  return (
    <box class="row">
      {COLORS.map((c) => (
        <box key={c.name} class={{ swatch: true, on: scene.color === c.rgb }} style={{ background: css(c.rgb) }}
          onClick={() => scene.set({ color: c.rgb })} />
      ))}
    </box>
  );
}

// (C updates its stats once a second: shown every frame, they'd change what
// kui draws every frame, and kui would be drawn again every frame to show it)
function Stats() {
  const stats = useHost("stats");
  return <text class="muted">{`${stats.fps} fps · ${stats.render_ms.toFixed(1)} ms/frame · frame count ${stats.renders}`}</text>;
}

function Panel({ filter, setFilter }) {
  const scene = useHost("scene");
  return (
    <box class="panel">
      <text class="title">Cube</text>
      <text class="muted">Drawn by <b>raylib</b>. JSX UI by <span class="key">kui</span>.</text>
      <Swatches />
      <box class="row">
        <button onClick={() => scene.set((now) => ({ spin: now.spin - 15 }))}>Slower</button>
        <text>{Math.round(scene.spin)}°/s</text>
        <button onClick={() => scene.set((now) => ({ spin: now.spin + 15 }))}>Faster</button>
      </box>
      <dial class="dial" value={scene.spin} rgb={scene.color} onChange={(spin) => scene.set({ spin })} />
      <input value={scene.label} placeholder="A label over the cube"
        onChange={(e) => scene.set({ label: e.value })}
        onSubmit={(e) => scene.set({ title: `kui-raylib: ${e.value}` })} />
      <text class="muted">Enter sets the window's title.</text>
      <text class="muted">The glass's backdrop filter</text>
      <select value={filter.name} onChange={(e) => setFilter(FILTERS.find((f) => f.name === e.value))}>
        {FILTERS.map((f) => <option key={f.name}>{f.name}</option>)}
      </select>
      <text class="code">{`backdrop-filter: ${filter.css};`}</text>
      <Stats />
    </box>
  );
}

function App() {
  const [filter, setFilter] = useState(FILTERS[1]);
  return (
    <box>
      <Panel filter={filter} setFilter={setFilter} />
      <box class="glass" style={{ backdropFilter: filter.css }}>
        <box style={{ height: 80, justifyContent: "center", alignItems: "center", width: "grow" }}>
          <text class="title" style={{ textAlign: "center", width: "grow" }}>{filter.name}</text>
        </box>
      </box>
    </box>
  );
}

mount(<App />);
