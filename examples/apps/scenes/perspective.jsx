// The harness's perspective scene in kui: a dashboard of panels (a
// shadow, a header, a list scrolling in its clip, each panel at its own
// speed, a floating button) on a plane in perspective, turning (CSS's
// perspective and rotateX/rotateY: the harness's camera, 50 degrees
// across, its focal length 1098px). Designed at 1024x1024 (scale-root).
// Try: kuiapp examples/apps/scenes/perspective.jsx --size 1024x1024
import { mount, addRules, useTime } from "kui";

addRules(`
:root { scale-root: 1024px 1024px 0.5; background: #c9ced8; font-family: "Open Sans"; }
.stage { width: grow; height: grow; perspective: 1098px; }
.plane { position: absolute; left: 0px; top: 0px; width: 1024px; height: 1024px; background: #edf0f5; transform-origin: center; }
.panel { position: absolute; width: 150px; height: 180px; flex-direction: column; background: #ffffff;
  box-shadow: 0px 4px 12px rgba(0, 0, 0, 0.35); }
.header { height: 24px; width: grow; padding: 4px 8px; }
.header text { font-size: 13px; color: #ffffff; }
.list { width: grow; height: grow; overflow: hidden; }
.rows { width: 150px; flex-direction: column; }
.row { width: 150px; height: 24px; align-items: center; gap: 6px; padding-left: 4px; }
.row.odd { background: #f5f7fc; }
.icon { width: 10px; height: 10px; }
.lines { flex-direction: column; width: 122px; overflow: hidden; }
.title { font-size: 10px; color: #33383f; }
.detail { font-size: 8px; color: #737985; }
.button { position: absolute; left: 116px; top: 146px; width: 26px; height: 26px; background: #f24d66;
  box-shadow: 0px 3px 8px rgba(0, 0, 0, 0.35); }
`);

const WORDS = [
  "inbox", "report", "draft", "meeting", "invoice", "travel", "notes", "budget", "design", "review",
  "launch", "photos", "summer", "project", "weekly", "update", "server", "backup", "music", "recipe",
  "garden", "family", "orders", "client", "roadmap", "tickets", "release", "metrics", "chart", "story",
];
const cap = (w) => w[0].toUpperCase() + w.slice(1);

// the harness's 64 titles, details and headers
const TEXTS = Array.from({ length: 64 }, (_, i) => {
  const a = WORDS[(i * 7) % WORDS.length], b = WORDS[(i * 13 + 5) % WORDS.length], c = WORDS[(i * 17 + 11) % WORDS.length];
  return {
    title: `${cap(a)} ${b} ${100 + ((i * 37) % 900)}`,
    detail: `${b}, ${c} and ${a}: ${2 + ((i * 11) % 40)} items`,
    header: `${cap(c)} ${a}`,
  };
});

const COLS = 6, ROWS = 5, LIST_ROWS = 30, ROW = 24, LIST = 156;

// a channel 0 to 1 as a hex pair
const hex = (v) => Math.round(Math.max(0, Math.min(1, v)) * 255).toString(16).padStart(2, "0");
const rgb = (r, g, b) => `#${hex(r)}${hex(g)}${hex(b)}`;

function Panel({ p, t }) {
  const x = 12 + (p % COLS) * 168, y = 12 + Math.floor(p / COLS) * 202;
  // its list scrolling, wrapping (moved by a transform: in its clip), the
  // rows it shows alone made (the harness draws all 30, clipped; an app's
  // list would make only these)
  const scroll = (t * (20 + 3 * p)) % (ROW * LIST_ROWS - LIST);
  const first = Math.floor(scroll / ROW), last = Math.min(LIST_ROWS - 1, Math.floor((scroll + LIST) / ROW));
  const rows = [];
  for (let r = first; r <= last; r++) {
    const k = (r * 37 + p * 11) % 64;
    rows.push(
      <box key={r} class={r & 1 ? "row odd" : "row"}>
        <box class="icon" style={{ background: rgb(0.9, 0.5 + 0.01 * r, 0.2) }} />
        <box class="lines">
          <text class="title">{TEXTS[k].title}</text>
          <text class="detail">{TEXTS[(k * 5 + 3) % 64].detail}</text>
        </box>
      </box>,
    );
  }
  return (
    <box class="panel" style={{ left: x, top: y }}>
      <box class="header" style={{ background: rgb(0.25, 0.45 + 0.015 * (p % 30), 0.85) }}>
        <text>{TEXTS[p % 64].header}</text>
      </box>
      <box class="list">
        <box class="rows" style={{ transform: `translateY(${first * ROW - scroll}px)` }}>{rows}</box>
      </box>
      <box class="button" />
    </box>
  );
}

function App() {
  const t = useTime();
  // (the harness's camera: turning about y, its top tipped toward it
  // about x: CSS's rotateX turns the top away)
  const yaw = 0.55 * Math.sin(0.4 * t) + 0.35, pitch = 0.3;
  const panels = [];
  for (let p = 0; p < COLS * ROWS; p++) panels.push(<Panel key={p} p={p} t={t} />);
  return (
    <box class="stage">
      <box class="plane" style={{ transform: `rotateX(${-pitch}rad) rotateY(${yaw}rad)` }}>{panels}</box>
    </box>
  );
}

mount(<App />);
