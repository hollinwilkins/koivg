// kui-raylib's panel: JSX over a raylib scene, and a pane of glass over the
// cube (backdrop-filter, togglable from the panel). Save this file while it runs:
// it's loaded again. The scene's functions are C's (main.c registers them,
// with typed adapters); GetFPS and SetWindowTitle are raylib's own, called
// by their signatures.
import { useState, mount, addRules } from "kui";
import { CFunction } from "ffi";

const setColor = new CFunction("set_color");
const setSpin = new CFunction("set_spin");
const getSpin = new CFunction("get_spin");
const setLabel = new CFunction("set_label");
const renderMs = new CFunction("render_ms");
const renders = new CFunction("renders");
const getFps = new CFunction("GetFPS", 0, "int");
const setTitle = new CFunction("SetWindowTitle", 1, "void", "string");

addRules(`
  :root { font-family: 'Open Sans'; font-size: 15px; color: #e8ebf2; padding: 16px; }
  .panel { width: 280px; flex-direction: column; gap: 12px; padding: 16px; border-radius: 12px;
    background: rgba(18, 20, 28, 0.82); box-shadow: 0px 4px 16px rgba(0, 0, 0, 0.4); }
  .glass { position: fixed; left: 50%; top: 50%; translate: 0 -50%; width: 420px; flex-direction: column; gap: 8px;
    padding: 20px; border-radius: 16px; background: rgba(18, 20, 28, 0.2); border: 1px rgba(255, 255, 255, 0.2); }
  /* (frosted: what's behind blurred and saturated, the fill lighter) */
  .frost { backdrop-filter: blur(14px) saturate(1.5); }
  .panel.frost { background: rgba(18, 20, 28, 0.45); }
  .title { font-size: 20px; }
  .muted { color: #9aa3b5; font-size: 13px; }
  .row { width: grow; gap: 8px; align-items: center; }
  .swatch { width: 36px; height: 28px; border-radius: 6px; border: 2px rgba(255, 255, 255, 0.15);
    transition: border-color 0.12s; }
  .swatch:hover { border: 2px rgba(255, 255, 255, 0.6); }
  .swatch.on { border: 2px #ffffff; }
  button { padding: 6px 12px; border-radius: 6px; background: #3a4256; color: #e8ebf2; transition: background 0.12s; }
  button:hover { background: #4b5570; }
  input { width: grow; padding: 6px 8px; border-radius: 6px; background: #262b38; color: #e8ebf2;
    border: 1px #3a4256; caret-color: #8fb4ff; selection-color: rgba(143, 180, 255, 0.35); }
  input:focus { border: 2px #8fb4ff; }
  .key { color: #8fb4ff; }
`);

const COLORS = [
  { name: "orange", rgb: [230, 120, 60] },
  { name: "teal", rgb: [40, 180, 170] },
  { name: "violet", rgb: [150, 100, 230] },
  { name: "gold", rgb: [235, 190, 60] },
];

function Swatches({ chosen, choose }) {
  return (
    <box class="row">
      {COLORS.map((c) => (
        <box key={c.name} class={{ swatch: true, on: chosen === c.name }} style={{ background: `rgb(${c.rgb.join(", ")})` }}
          onClick={() => choose(c)} />
      ))}
    </box>
  );
}

// (once a second: shown every frame, it'd change what kui draws every frame,
// and kui would be drawn again every frame to show it)
let stats = { at: 0, text: "" };
function statsText() {
  const now = Date.now();
  if (now - stats.at >= 1000) {
    stats = { at: now, text: `${getFps.invoke()} fps · kui drawn ${renders.invoke()} times, last in ${renderMs.invoke().toFixed(1)} ms` };
  }
  return stats.text;
}

function Panel({ frost, toggleFrost }) {
  const [chosen, setChosen] = useState("orange");
  const [label, setLabelText] = useState("kui + raylib");
  const spin = getSpin.invoke();
  const choose = (c) => {
    setChosen(c.name);
    setColor.invoke(c.rgb[0], c.rgb[1], c.rgb[2]);
  };
  return (
    <box class={{ panel: true, frost }}>
      <text class="title">Cube</text>
      <text class="muted">Drawn by <b>raylib</b>; this panel by <span class="key">kui</span>, in JSX.</text>
      <Swatches chosen={chosen} choose={choose} />
      <box class="row">
        <button onClick={() => setSpin.invoke(spin - 15)}>Slower</button>
        <text>{Math.round(spin)}°/s</text>
        <button onClick={() => setSpin.invoke(spin + 15)}>Faster</button>
      </box>
      <input value={label} placeholder="A label over the cube"
        onChange={(e) => { setLabelText(e.value); setLabel.invoke(e.value); }}
        onSubmit={(e) => setTitle.invoke(`kui-raylib: ${e.value}`)} />
      <text class="muted">Enter sets the window's title.</text>
      <button onClick={toggleFrost}>{frost ? "Frosted glass: on" : "Frosted glass: off"}</button>
      <text class="muted">{statsText()}</text>
    </box>
  );
}

function App() {
  const [frost, setFrost] = useState(true);
  return (
    <box>
      <Panel frost={frost} toggleFrost={() => setFrost(!frost)} />
      <box class={{ glass: true, frost }}>
        <text class="title">Behind the glass</text>
        <text class="muted">raylib's scene shows through, blurred by kui's backdrop-filter. Toggle it from the panel.</text>
      </box>
    </box>
  );
}

mount(<App />);
