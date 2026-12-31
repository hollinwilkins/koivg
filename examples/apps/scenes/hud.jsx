// The harness's hud scene in kui: a holographic heads-up display. A grid
// floor receding, a core dial, two panels turned toward the eye, a strip
// along the top, each a plane in perspective (CSS's perspective and
// rotateX/rotateY) of line work (koivg's calls) and text; a glow under it
// all (the whole of it again, blurred and screened: filter and
// mix-blend-mode), and a scan line going down. Designed at 1024x1024
// (scale-root). Try: kuiapp examples/apps/scenes/hud.jsx --size 1024x1024
import { mount, addRules, useTime } from "kui";
import { PI, RULES, Plane, Lines, Say, stroke, fill, rect, circle, line, arc, brackets } from "./lines.jsx";

addRules(`
@font-face { font-family: "IBM Plex Mono"; src: url(../../../tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf); }
:root { scale-root: 1024px 1024px 0.5; background: #000308; font-family: "IBM Plex Mono"; }
.screen { position: absolute; left: 0px; top: 0px; width: 1024px; height: 1024px; }
.glow { filter: blur(7px); mix-blend-mode: screen; }
.screened { mix-blend-mode: screen; }
${RULES}
`);

const cyan = (a) => [0.35, 0.85, 1.0, a];
const amber = (a) => [1.0, 0.62, 0.2, a];
const PALE = [0.85, 0.97, 1.0, 1.0];
const SIZE = 1024;
const pad = (n, w) => String(n).padStart(w, "0");
const right = (n, w) => String(n).padStart(w, " ");

function wave(x, t) {
  return 0.55 * Math.sin(x * 9 + t * 2.1) + 0.3 * Math.sin(x * 23 - t * 3.7) + 0.15 * Math.sin(x * 57 + t * 1.3);
}

// the night behind it
function night(kvg) {
  kvg.setStroke(0);
  kvg.setFill(kvg.FILL_NON_ZERO);
  kvg.setFillRadialGradient(0.5 * SIZE, 0.45 * SIZE, 0, 0.5 * SIZE, 0.45 * SIZE, 0.8 * SIZE,
    [[0, [0.03, 0.09, 0.14, 1]], [1, [0, 0.01, 0.03, 1]]]);
  kvg.drawRect(0, 0, SIZE, SIZE);
}

// the grid floor, receding, and pulses running out over it
function Floor({ t }) {
  const px = 0.5 * SIZE, py = 0.97 * SIZE, step = 56, reach = 22 * step;
  const x = px - reach, y = py - 2 * reach;
  const draw = (kvg) => {
    const drift = (t * 30) % step;
    stroke(kvg, 1, cyan(0.16));
    for (let gx = -reach; gx <= reach; gx += step) line(kvg, px + gx, py - 2 * reach, px + gx, py + 4 * step);
    for (let gy = -2 * reach; gy <= 4 * step; gy += step) line(kvg, px - reach, py + gy + drift, px + reach, py + gy + drift);
    for (let i = 0; i < 3; i++) {
      const phase = (t * 0.25 + i / 3) % 1;
      stroke(kvg, 2, cyan(0.5 * (1 - phase)));
      arc(kvg, px, py - 7 * step, phase * 10 * step, 0, 2 * PI);
    }
  };
  return (
    <Plane x={x} y={y} w={2 * reach} h={2 * reach + 5 * step} px={px} py={py} pitch={-1.22}>
      <Lines draw={draw} ox={x} oy={y} />
    </Plane>
  );
}

// the core: rings of ticks and arcs about a readout, a sweep going round
function Core({ t }) {
  const cx = 0.5 * SIZE, cy = 0.45 * SIZE, x = cx - 300, y = cy - 300;
  const level = 0.62 + 0.3 * Math.sin(0.6 * t) * Math.sin(0.23 * t + 1);
  const orbit = 0.9 * t;
  const draw = (kvg) => {
    // a haze behind it
    kvg.setStroke(0);
    kvg.setFill(kvg.FILL_NON_ZERO);
    kvg.setFillRadialGradient(cx, cy, 0, cx, cy, 290, [[0, cyan(0.16)], [1, cyan(0)]]);
    circle(kvg, cx, cy, 290);
    stroke(kvg, 1, cyan(0.35));
    arc(kvg, cx, cy, 262, 0, 2 * PI);
    // ticks, every tenth long
    for (let i = 0; i < 120; i++) {
      const a = (i * 2 * PI) / 120 + 0.05 * t;
      const r0 = i % 10 === 0 ? 228 : 238, r1 = 248;
      stroke(kvg, i % 10 === 0 ? 2.5 : 1.2, cyan(i % 10 === 0 ? 0.9 : 0.55));
      line(kvg, cx + r0 * Math.cos(a), cy + r0 * Math.sin(a), cx + r1 * Math.cos(a), cy + r1 * Math.sin(a));
    }
    // a dashed ring, crawling
    kvg.setFill(kvg.FILL_NONE);
    kvg.setStroke({ width: 3, dashes: [4, 9], dashOffset: t * 40 });
    kvg.setStrokeColor(cyan(0.7));
    arc(kvg, cx, cy, 214, 0, 2 * PI);
    // heavy segments one way, light arcs the other
    const segments = [[0, 0.9], [1.2, 0.4], [1.9, 1.3], [3.6, 0.25], [4.1, 1.5]];
    segments.forEach(([a, span], i) => {
      stroke(kvg, 13, i === 3 ? amber(0.8) : cyan(0.5));
      arc(kvg, cx, cy, 190, a + 0.35 * t, a + span + 0.35 * t);
    });
    for (let i = 0; i < 3; i++) {
      const a = (i * 2 * PI) / 3 - 0.7 * t;
      stroke(kvg, 2.5, cyan(0.8));
      arc(kvg, cx, cy, 166, a, a + 1.5);
    }
    // the sweep
    kvg.pushScope();
    kvg.translate(cx, cy);
    kvg.rotate(1.1 * t);
    kvg.setStroke(0);
    kvg.setFill(kvg.FILL_NON_ZERO);
    kvg.setFillSweepGradient(0, 0, 0, 2 * PI, [[0, cyan(0)], [0.8, cyan(0)], [1, cyan(0.4)]]);
    circle(kvg, 0, 0, 150);
    stroke(kvg, 2, cyan(0.9));
    line(kvg, 0, 0, 150, 0);
    kvg.popScope();
    // the gauge
    const g0 = 0.75 * PI, g1 = 2.25 * PI;
    stroke(kvg, 8, cyan(0.15));
    arc(kvg, cx, cy, 122, g0, g1);
    stroke(kvg, 8, level > 0.85 ? amber(0.95) : cyan(0.95));
    arc(kvg, cx, cy, 122, g0, g0 + (g1 - g0) * level);
    stroke(kvg, 1.5, cyan(0.6));
    arc(kvg, cx, cy, 96, 0, 2 * PI);
    for (let i = 0; i < 4; i++) {
      const a = i * 0.5 * PI + 0.25 * PI;
      line(kvg, cx + 70 * Math.cos(a), cy + 70 * Math.sin(a), cx + 88 * Math.cos(a), cy + 88 * Math.sin(a));
    }
    // a satellite, and its trail
    stroke(kvg, 2, cyan(0.4));
    arc(kvg, cx, cy, 226, orbit - 0.6, orbit);
    fill(kvg, cyan(1));
    circle(kvg, cx + 226 * Math.cos(orbit), cy + 226 * Math.sin(orbit), 5);
  };
  return (
    <Plane x={x} y={y} w={600} h={600} px={cx} py={cy} yaw={0.1 * Math.sin(0.3 * t)} pitch={0.16}>
      <Lines draw={draw} ox={x} oy={y} />
      <Say x={cx} y={cy - 40} ox={x} oy={y} size={12} color={cyan(0.75)} anchor="center">CORE OUTPUT</Say>
      <Say x={cx} y={cy + 4} ox={x} oy={y} size={46} color={PALE} anchor="center">{(100 * level).toFixed(1).padStart(4, "0")}</Say>
      <Say x={cx} y={cy + 44} ox={x} oy={y} size={12} color={cyan(0.75)} anchor="center">PERCENT  //  STABLE</Say>
    </Plane>
  );
}

// a panel's frame (glass, an edge, brackets, a rule under its header) and
// its header's text
function frame(kvg, x0, y0, x1, y1) {
  fill(kvg, cyan(0.07));
  rect(kvg, x0, y0, x1, y1);
  stroke(kvg, 1, cyan(0.45));
  rect(kvg, x0, y0, x1, y1);
  stroke(kvg, 3, cyan(0.95));
  brackets(kvg, x0 - 6, y0 - 6, x1 + 6, y1 + 6, 22);
  stroke(kvg, 1, cyan(0.4));
  line(kvg, x0 + 16, y0 + 40, x1 - 16, y0 + 40);
}

function Header({ x0, y0, x1, ox, oy, title, t }) {
  return [
    <Say key="title" x={x0 + 16} y={y0 + 14} ox={ox} oy={oy} size={15} color={PALE}>{title}</Say>,
    <Say key="ch" x={x1 - 16} y={y0 + 18} ox={ox} oy={oy} size={9} color={cyan(0.6)} anchor="top-right">
      {`CH-${pad((Math.floor(t * 0.5) % 24) + 1, 2)}`}
    </Say>,
  ];
}

// a panel turned toward the eye: px, py its center
function Panel({ px, yaw, t, children, draw }) {
  const py = 0.47 * SIZE, w = 280, h = 440;
  const x0 = px - 0.5 * w, y0 = py - 0.5 * h, x = x0 - 12, y = y0 - 12;
  return (
    <Plane x={x} y={y} w={w + 24} h={h + 24} px={px} py={py} yaw={yaw} pitch={0.04}>
      <Lines draw={(kvg) => { frame(kvg, x0, y0, x0 + w, y0 + h); draw(kvg, x0, y0, x0 + w, y0 + h); }} ox={x} oy={y} />
      {children(x0, y0, x0 + w, y0 + h, x, y)}
    </Plane>
  );
}

// diagnostics: bars, and a trace under them
function Left({ t }) {
  const values = Array.from({ length: 9 }, (_, i) => 0.5 + 0.42 * Math.sin(0.8 * t + 1.7 * i) * Math.cos(0.31 * t + i));
  const draw = (kvg, x0, y0, x1, y1) => {
    values.forEach((v, i) => {
      const y = y0 + 56 + i * 23, bx = x0 + 84, bw = 140;
      fill(kvg, cyan(0.12));
      rect(kvg, bx, y + 2, bx + bw, y + 10);
      fill(kvg, v > 0.85 ? amber(0.9) : cyan(0.85));
      rect(kvg, bx, y + 2, bx + bw * v, y + 10);
    });
    // the trace, in its box
    const tx0 = x0 + 16, tx1 = x1 - 16, ty0 = y1 - 140, ty1 = y1 - 22, mid = 0.5 * (ty0 + ty1);
    stroke(kvg, 1, cyan(0.14));
    for (let i = 0; i <= 4; i++) line(kvg, tx0, ty0 + ((ty1 - ty0) * i) / 4, tx1, ty0 + ((ty1 - ty0) * i) / 4);
    for (let i = 0; i <= 6; i++) line(kvg, tx0 + ((tx1 - tx0) * i) / 6, ty0, tx0 + ((tx1 - tx0) * i) / 6, ty1);
    stroke(kvg, 1.8, cyan(0.95));
    kvg.beginPath();
    for (let i = 0; i <= 96; i++) {
      const u = i / 96;
      const x = tx0 + (tx1 - tx0) * u, y = mid - 0.42 * (ty1 - ty0) * wave(u, t) * Math.sin(PI * u);
      if (i === 0) kvg.moveTo(x, y);
      else kvg.lineTo(x, y);
    }
    kvg.endPath();
  };
  return (
    <Panel px={0.165 * SIZE} yaw={-0.62} t={t} draw={draw}>
      {(x0, y0, x1, y1, ox, oy) => [
        <Header key="h" x0={x0} y0={y0} x1={x1} ox={ox} oy={oy} title="DIAGNOSTICS" t={t} />,
        ...values.flatMap((v, i) => {
          const y = y0 + 56 + i * 23;
          return [
            <Say key={`n${i}`} x={x0 + 16} y={y} ox={ox} oy={oy} size={9} color={cyan(0.7)}>{`NODE-${pad(i + 1, 2)}`}</Say>,
            <Say key={`v${i}`} x={x1 - 16} y={y} ox={ox} oy={oy} size={9} color={PALE} anchor="top-right">{right(Math.trunc(v * 100), 3)}</Say>,
          ];
        }),
        <Say key="sig" x={x0 + 16} y={y1 - 158} ox={ox} oy={oy} size={9} color={cyan(0.7)}>
          {`SIGNAL  ${(2.4 + 0.3 * Math.sin(t)).toFixed(2)} kHz`}
        </Say>,
      ]}
    </Panel>
  );
}

const WORDS = ["SYNC", "LINK", "TRIM", "GRID", "VECT", "FLUX", "HOLD", "PING", "SCAN", "LOCK"];

// telemetry: a chart, gauges and a log
function Right({ t }) {
  const gauges = [0, 1, 2].map((i) => 0.5 + 0.4 * Math.sin(0.5 * t + 2.1 * i));
  const draw = (kvg, x0, y0, x1) => {
    // the chart: two series scrolling, the first over a fill
    const cx0 = x0 + 16, cx1 = x1 - 16, cy0 = y0 + 56, cy1 = y0 + 186;
    stroke(kvg, 1, cyan(0.14));
    for (let i = 0; i <= 4; i++) line(kvg, cx0, cy0 + ((cy1 - cy0) * i) / 4, cx1, cy0 + ((cy1 - cy0) * i) / 4);
    for (let s = 0; s < 2; s++) {
      kvg.beginPath();
      for (let i = 0; i <= 48; i++) {
        const u = i / 48, q = u * 3 + t * 0.6 + s * 1.3;
        const v = 0.5 + 0.28 * Math.sin(q * 2.3) + 0.14 * Math.sin(q * 5.1 + s);
        const x = cx0 + (cx1 - cx0) * u, y = cy1 - (cy1 - cy0) * v;
        if (i === 0) kvg.moveTo(x, y);
        else kvg.lineTo(x, y);
      }
      if (s === 0) {
        kvg.lineTo(cx1, cy1);
        kvg.lineTo(cx0, cy1);
        kvg.close();
        kvg.setStroke(1.8);
        kvg.setStrokeColor(cyan(0.95));
        kvg.setFill(kvg.FILL_NON_ZERO);
        kvg.setFillLinearGradient(cx0, cy0, cx0, cy1, [[0, cyan(0.3)], [1, cyan(0)]]);
      } else stroke(kvg, 1.5, amber(0.85));
      kvg.endPath();
    }
    // three gauges
    gauges.forEach((v, i) => {
      const gx = cx0 + ((cx1 - cx0) * (0.5 + i)) / 3, gy = y0 + 236, r = 28;
      stroke(kvg, 5, cyan(0.15));
      arc(kvg, gx, gy, r, 0, 2 * PI);
      stroke(kvg, 5, i === 1 ? amber(0.9) : cyan(0.9));
      arc(kvg, gx, gy, r, -0.5 * PI, -0.5 * PI + 2 * PI * v);
    });
  };
  // the log, scrolling up a line at a time
  const first = Math.floor(t * 2.5);
  return (
    <Panel px={0.835 * SIZE} yaw={0.62} t={t} draw={draw}>
      {(x0, y0, x1, y1, ox, oy) => {
        const cx0 = x0 + 16, cx1 = x1 - 16;
        return [
          <Header key="h" x0={x0} y0={y0} x1={x1} ox={ox} oy={oy} title="TELEMETRY" t={t} />,
          ...gauges.flatMap((v, i) => {
            const gx = cx0 + ((cx1 - cx0) * (0.5 + i)) / 3, gy = y0 + 236;
            return [
              <Say key={`g${i}`} x={gx} y={gy} ox={ox} oy={oy} size={11} color={PALE} anchor="center">{pad(Math.trunc(v * 99), 2)}</Say>,
              <Say key={`l${i}`} x={gx} y={gy + 40} ox={ox} oy={oy} size={8} color={cyan(0.6)} anchor="center">{WORDS[(i * 3 + 1) % 10]}</Say>,
            ];
          }),
          ...[0, 1, 2, 3, 4, 5].map((i) => {
            const n = first + i;
            const code = Math.floor(Math.imul(n, 2654435761) >>> 0) >>> 16;
            const text = `0x${(code & 0xffff).toString(16).toUpperCase().padStart(4, "0")}  ${WORDS[n % 10]}  ${WORDS[(n * 7 + 3) % 10]}  ${right(code % 1000, 3)}`;
            return <Say key={`log${i}`} x={cx0} y={y0 + 300 + i * 20} ox={ox} oy={oy} size={9} color={i === 5 ? amber(0.95) : cyan(0.35 + 0.1 * i)}>{text}</Say>;
          }),
        ];
      }}
    </Panel>
  );
}

// the top strip, flat
function Top({ t }) {
  const y = 46;
  const marker = 60 + (SIZE - 120) * (0.5 + 0.45 * Math.sin(0.4 * t));
  const draw = (kvg) => {
    stroke(kvg, 1, cyan(0.4));
    line(kvg, 60, y, SIZE - 60, y);
    for (let i = 0; i <= 40; i++) {
      const x = 60 + ((SIZE - 120) * i) / 40;
      line(kvg, x, y, x, y + (i % 5 === 0 ? 10 : 5));
    }
    stroke(kvg, 3, cyan(0.95));
    line(kvg, marker, y - 8, marker, y + 12);
  };
  const s = Math.floor(t);
  return [
    <Lines key="lines" draw={draw} />,
    <Say key="l" x={60} y={y - 12} size={12} color={cyan(0.9)} anchor="bottom-left">HUD // ALL SYSTEMS NOMINAL</Say>,
    <Say key="r" x={SIZE - 60} y={y - 12} size={12} color={cyan(0.9)} anchor="bottom-right">
      {`T+${pad(Math.floor(s / 3600), 2)}:${pad(Math.floor(s / 60) % 60, 2)}:${pad(s % 60, 2)}.${Math.floor(t * 10) % 10}`}
    </Say>,
    <Say key="m" x={0.5 * SIZE} y={y - 12} size={10} color={amber(0.9)} anchor="bottom-center">{`< ${pad(Math.floor(marker) % 1000, 3)} >`}</Say>,
  ];
}

function Content({ t }) {
  return [<Floor key="floor" t={t} />, <Core key="core" t={t} />, <Left key="left" t={t} />, <Right key="right" t={t} />, <Top key="top" t={t} />];
}

// a scan line going down
function scan(t) {
  return (kvg) => {
    const band = 140, y = ((t * 0.2) % 1) * (SIZE + band) - band;
    kvg.setStroke(0);
    kvg.setFill(kvg.FILL_NON_ZERO);
    kvg.setFillLinearGradient(0, y, 0, y + band, [[0, cyan(0)], [0.8, cyan(0.07)], [1, cyan(0)]]);
    rect(kvg, 0, y, SIZE, y + band);
  };
}

function App() {
  const t = useTime();
  return (
    <box class="screen">
      <Lines draw={night} />
      <box class="screen glow"><Content t={t} /></box>
      <box class="screen"><Content t={t} /></box>
      <Lines draw={scan(t)} cls="screened" />
    </box>
  );
}

mount(<App />);
