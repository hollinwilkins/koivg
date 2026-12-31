// The harness's white-room scene in kui: clear sheets in a white space,
// only grey line work on them (keys with a corner cut in staircased
// clusters, rings with a notch and lines through them, fine grids, waves,
// rows of dots, outlined numerals). Sheets alike stand on a circle, seen
// from behind (mirrored), round it further off and out of focus (filter:
// blur); one stands near, facing us, in focus. Each sheet a plane in
// perspective (CSS's translate3d, rotateX/rotateY), its line work koivg's
// calls, its text kui's (outlined: -webkit-text-stroke). Designed at
// 1024x1024 (scale-root).
// Try: kuiapp examples/apps/scenes/white-room.jsx --size 1024x1024
import { mount, addRules, useTime } from "kui";
import { PI, FOCAL, RULES, Plane, Lines, Say, css, stroke, fill, rect, line, arc } from "./lines.jsx";

addRules(`
@font-face { font-family: "IBM Plex Mono"; src: url(../../../tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf); }
:root { scale-root: 1024px 1024px 0.5; background: #f8f8f8; font-family: "IBM Plex Mono"; }
.screen { position: absolute; left: 0px; top: 0px; width: 1024px; height: 1024px; }
.outline { position: absolute; color: transparent; -webkit-text-stroke-width: 1.2px; }
${RULES}
`);

const SIZE = 1024;
const ink = (a) => [0.2, 0.22, 0.24, a];

function hash(n) {
  const h = Math.imul(n, 2654435761) >>> 0;
  return ((h >>> 8) & 0xffff) / 65535;
}

// the room: white, the light falling off below, shapes in it out of focus
function room(kvg) {
  kvg.setStroke(0);
  kvg.setFill(kvg.FILL_NON_ZERO);
  kvg.setFillLinearGradient(0, 0.3 * SIZE, 0, SIZE, [[0, [0.97, 0.97, 0.97, 1]], [1, [0.9, 0.91, 0.92, 1]]]);
  kvg.drawRect(0, 0, SIZE, SIZE);
  for (let i = 0; i < 6; i++) {
    const bx = SIZE * (0.04 + 0.17 * i + 0.05 * hash(i)), by = SIZE * (0.45 + 0.1 * hash(i + 9));
    const bw = SIZE * (0.08 + 0.05 * hash(i + 3)), bh = SIZE * (0.25 + 0.15 * hash(i + 5));
    kvg.setFillColor([0.8, 0.81, 0.83, 0.3 + 0.2 * hash(i + 1)]);
    kvg.drawBlur(bx, by, bw, bh, [0.45 * bw, 0.45 * bw, 0.15 * bw, 0.15 * bw], 22);
  }
}

// a key: a box, one corner cut, marks at its top left
function key(kvg, x, y, w, h, corner, marks, lit, a) {
  const c = 0.32 * h;
  const px = [x, x + w, x + w, x], py = [y, y, y + h, y + h];
  kvg.beginPath();
  for (let i = 0; i < 4; i++) {
    const to = (vx, vy) => (i === 0 ? kvg.moveTo(vx, vy) : kvg.lineTo(vx, vy));
    if (i !== corner) {
      to(px[i], py[i]);
      continue;
    }
    // the cut: from along the edge in, to along the next one
    const prev = (i + 3) & 3, next = (i + 1) & 3;
    const lp = Math.max(Math.abs(px[prev] - px[i]) + Math.abs(py[prev] - py[i]), 1e-3);
    const ln = Math.max(Math.abs(px[next] - px[i]) + Math.abs(py[next] - py[i]), 1e-3);
    to(px[i] + ((px[prev] - px[i]) * c) / lp, py[i] + ((py[prev] - py[i]) * c) / lp);
    kvg.lineTo(px[i] + ((px[next] - px[i]) * c) / ln, py[i] + ((py[next] - py[i]) * c) / ln);
  }
  kvg.close();
  kvg.setStroke(1.25);
  kvg.setStrokeColor(ink(a));
  if (lit > 0) {
    kvg.setFill(kvg.FILL_NON_ZERO);
    kvg.setFillColor(ink(0.14 * lit * a));
  } else kvg.setFill(kvg.FILL_NONE);
  kvg.endPath();
  const m = 0.2 * h;
  stroke(kvg, 1, ink(0.9 * a));
  for (let i = 0; i < marks; i++) {
    const mx = x + 0.16 * w + i * 1.5 * m, my = y + 0.2 * h;
    rect(kvg, mx, my, mx + m, my + 1.5 * m);
  }
}

// keys in rows, each row stepped along (a staircase), some missing, one lit
function cluster(kvg, x, y, cols, rows, size, seed, t, a) {
  const lit = Math.floor(t * 1.3 + seed * 3) % (cols * rows);
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      const n = seed * 131 + r * cols + c;
      if (hash(n) < 0.12) continue;
      const kx = x + c * 1.08 * size + r * 0.42 * size, ky = y + r * 0.74 * size + 0.06 * size * c;
      key(kvg, kx, ky, size, 0.66 * size, Math.floor(hash(n + 5) * 4) & 1 ? 1 : 0, 1 + Math.floor(hash(n + 3) * 3), r * cols + c === lit ? 1 : 0, a);
    }
  }
}

// rings: two whole, one outside with a notch stepped in, ticks, and long
// lines running through
function rings(kvg, cx, cy, r, t, a, reach) {
  stroke(kvg, 1.3, ink(0.85 * a));
  arc(kvg, cx, cy, r, 0, 2 * PI);
  stroke(kvg, 1, ink(0.6 * a));
  arc(kvg, cx, cy, 0.74 * r, 0, 2 * PI);
  // the outer one: round from the notch, stepped in, round again
  const o = 1.16 * r, turn = 0.05 * Math.sin(0.25 * t), a0 = -2.2 + turn, a1 = -1.75 + turn;
  stroke(kvg, 1.2, ink(0.75 * a));
  kvg.beginPath();
  kvg.moveTo(cx + o * Math.cos(a1), cy + o * Math.sin(a1));
  kvg.arcTo(cx + o * Math.cos(a1 + PI), cy + o * Math.sin(a1 + PI), o, o, 0, false, true);
  kvg.arcTo(cx + o * Math.cos(a0), cy + o * Math.sin(a0), o, o, 0, false, true);
  const q = 1.06 * r, am = 0.5 * (a0 + a1);
  kvg.lineTo(cx + q * Math.cos(a0 + 0.06), cy + q * Math.sin(a0 + 0.06));
  kvg.lineTo(cx + q * Math.cos(am), cy + q * Math.sin(am));
  kvg.lineTo(cx + o * Math.cos(a1 - 0.08), cy + o * Math.sin(a1 - 0.08));
  kvg.endPath();
  // nested brackets on its left
  stroke(kvg, 0.9, ink(0.45 * a));
  for (let i = 0; i < 4; i++) {
    const b = r * (0.62 + 0.12 * i), x0 = cx - b, y0 = cy - 0.55 * b, y1 = cy + 0.55 * b;
    kvg.beginPath();
    kvg.moveTo(x0 + 0.3 * b, y0 - 0.1 * b);
    kvg.lineTo(x0, y0);
    kvg.lineTo(x0, y1);
    kvg.lineTo(x0 + 0.3 * b, y1 + 0.1 * b);
    kvg.endPath();
  }
  // ticks on the inner ring, and short marks inside
  stroke(kvg, 1, ink(0.6 * a));
  for (let i = 0; i < 12; i++) {
    const g = (i * PI) / 6 + 0.1 * t;
    line(kvg, cx + 0.74 * r * Math.cos(g), cy + 0.74 * r * Math.sin(g), cx + 0.84 * r * Math.cos(g), cy + 0.84 * r * Math.sin(g));
  }
  for (let i = 0; i < 9; i++) {
    const mx = cx - 0.5 * r + r * hash(i + 40), my = cy - 0.4 * r + 0.8 * r * hash(i + 50);
    line(kvg, mx, my, mx + 0.08 * r, my);
  }
  // the lines through
  stroke(kvg, 0.8, ink(0.4 * a));
  for (let i = 0; i < 6; i++) {
    const ly = cy - 0.25 * r + 0.1 * r * i + 0.04 * r * hash(i + 60);
    line(kvg, cx - reach * (0.6 + 0.4 * hash(i + 70)), ly, cx + reach * (0.4 + 0.3 * hash(i + 80)), ly - 0.03 * r * i);
  }
}

// a fine lattice
function grid(kvg, x, y, w, h, nx, ny, a) {
  stroke(kvg, 0.7, ink(0.4 * a));
  for (let i = 0; i <= nx; i++) line(kvg, x + (w * i) / nx, y, x + (w * i) / nx, y + h);
  for (let i = 0; i <= ny; i++) line(kvg, x, y + (h * i) / ny, x + w, y + (h * i) / ny);
}

function wave(kvg, x, y, w, h, t, a) {
  stroke(kvg, 1, ink(0.6 * a));
  kvg.beginPath();
  for (let i = 0; i <= 60; i++) {
    const u = i / 60;
    const v = y + 0.5 * h * (1 - Math.sin(u * 4 * PI + t) * (0.6 + 0.4 * Math.sin(u * 3 - 0.5 * t)));
    if (i === 0) kvg.moveTo(x + w * u, v);
    else kvg.lineTo(x + w * u, v);
  }
  kvg.endPath();
}

function dots(kvg, x, y, cols, rows, step, a) {
  fill(kvg, ink(0.9 * a));
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) rect(kvg, x + c * step, y + r * step, x + c * step + 3, y + r * step + 3);
  }
}

// a few lines of small text
const WORDS = ["TRK", "HLD", "STBY", "GATE", "RLY", "CNTCT", "SECT", "VCTR", "DOCK", "LIFT", "SEAL", "PWR"];
function notes(x, y, size, a, seed, lines, ox, oy) {
  return Array.from({ length: lines }, (_, i) => {
    const n = seed * 17 + i;
    const text = `${WORDS[n % 12]} ${String(Math.floor(hash(n) * 99)).padStart(2, "0")}.${Math.floor(hash(n + 1) * 9)} ${WORDS[(n * 5 + 3) % 12]}`;
    return <Say key={`note${seed}.${i}`} x={x} y={y + i * 1.45 * size} ox={ox} oy={oy} size={size} color={ink(a)}>{text}</Say>;
  });
}

// text in outline (its stroke's color ink's, no fill)
function Outline({ x, y, ox, oy, size, a, children }) {
  return <text class="outline" style={{ left: x - ox, top: y - oy, fontSize: size, WebkitTextStrokeColor: css(ink(a)) }}>{children}</text>;
}

// the sheets on the circle: alike, in two tiers (the upper half a step
// round), swaying round it, drawn far to near, seen from behind; each out
// of focus as far as it is round
const W = 360, H = 270, SHEETS = 10;
const FRONT = 1.7 * SIZE, SCALE = (1.35 * SIZE) / FOCAL, RADIUS = 900, STEP = 0.42;

function Sheet({ i, a, depth, t }) {
  const up = i < 5 ? 0 : 0.31 * SIZE;
  const px = 0.5 * SIZE, py = 0.38 * SIZE + 5 * Math.sin(0.6 * t + i);
  const x0 = px - 0.5 * W, y0 = py - 0.5 * H, x = x0 - 40, y = y0 - 40;
  const a2 = (i < 5 ? 0.5 : 0.4) + 0.4 * depth;
  // (where the harness's pose puts (px, py), in CSS's space: the screen's
  // pixels from its center, z toward the camera, 0 where it's unscaled)
  const move = [
    RADIUS * Math.sin(a) - (px - 0.5 * SIZE),
    -(0.12 * SIZE + up) - (py - 0.5 * SIZE),
    FOCAL + (-FRONT) / SCALE - RADIUS + RADIUS * Math.cos(a),
  ];
  const blur = 1.2 + (i < 5 ? 0 : 1.5) + 6 * (1 - depth);
  const draw = (kvg) => {
    grid(kvg, x0 + 0.04 * W, y0 + 0.5 * H, 0.3 * W, 0.42 * H, 10, 8, a2);
    wave(kvg, x0 + 0.04 * W, y0 + 0.2 * H, 0.45 * W, 0.2 * H, t + i, a2);
    rings(kvg, x0 + 0.72 * W, y0 + 0.42 * H, 0.2 * H, t + i, a2, 0.4 * W);
    cluster(kvg, x0 + 0.36 * W, y0 + 0.58 * H, 3, 3, 0.075 * W, i + 1, t, a2);
    dots(kvg, x0 + 0.06 * W, y0 + 0.08 * H, 8, 1, 0.035 * W, a2);
  };
  return (
    <Plane x={x} y={y} w={W + 80} h={H + 80} px={px} py={py} yaw={a} pitch={i < 5 ? 0.02 : -0.08} move={move} mirror
      stage={{ filter: `blur(${blur.toFixed(2)}px)` }}>
      <Lines draw={draw} ox={x} oy={y} />
      {notes(x0 + 0.72 * W, y0 + 0.72 * H, 7, 0.7 * a2, i, 4, x, y)}
      <Outline x={x0 + 0.5 * W} y={y0 + 0.05 * H} ox={x} oy={y} size={30} a={0.6 * a2}>{`${1 + i}${String.fromCharCode(65 + i)}`}</Outline>
    </Plane>
  );
}

// the near sheet: a ring and its grid, keys round it, its title
function Near({ t }) {
  const nx = 0.5 * SIZE, ny = 0.6 * SIZE, w = 1.02 * SIZE, h = 0.56 * SIZE;
  const x0 = nx - 0.5 * w, y0 = ny - 0.5 * h, x = x0 - 20, y = y0 - 20;
  const draw = (kvg) => {
    stroke(kvg, 0.8, ink(0.4));
    line(kvg, x0 + 0.08 * w, y0 + 0.04 * h + 92, x0 + 0.08 * w, y0 + 0.9 * h);
    rings(kvg, x0 + 0.64 * w, y0 + 0.46 * h, 0.3 * h, t, 1, 0.5 * w);
    cluster(kvg, x0 + 0.13 * w, y0 + 0.38 * h, 2, 2, 64, 11, t, 1);
    cluster(kvg, x0 + 0.17 * w, y0 + 0.66 * h, 4, 2, 64, 23, t * 0.8, 1);
    cluster(kvg, x0 + 0.55 * w, y0 + 0.76 * h, 2, 2, 70, 37, t * 1.1, 1);
    // a stack of slots, and a bar beside them
    stroke(kvg, 1, ink(0.55));
    for (let i = 0; i < 4; i++) rect(kvg, x0 + 0.32 * w, y0 + (0.2 + 0.045 * i) * h, x0 + 0.36 * w, y0 + (0.225 + 0.045 * i) * h);
    rect(kvg, x0 + 0.27 * w, y0 + 0.14 * h, x0 + 0.282 * w, y0 + 0.4 * h);
    dots(kvg, x0 + 0.88 * w, y0 + 0.3 * h, 5, 3, 13, 0.7);
    dots(kvg, x0 + 0.88 * w, y0 + 0.4 * h, 5, 2, 13, 0.7);
    stroke(kvg, 1, ink(0.5));
    rect(kvg, x0 + 0.93 * w, y0 + 0.08 * h, x0 + 0.99 * w, y0 + 0.16 * h);
  };
  return (
    <Plane x={x} y={y} w={w + 40} h={h + 40} px={nx} py={ny} yaw={0.16 + 0.03 * Math.sin(0.17 * t)} pitch={0.03}>
      <Lines draw={draw} ox={x} oy={y} />
      <Outline x={x0 + 0.08 * w} y={y0 + 0.04 * h} ox={x} oy={y} size={56} a={0.55}>04</Outline>
      <Say x={x0 + 0.08 * w} y={y0 + 0.04 * h + 66} ox={x} oy={y} size={17} color={ink(0.9)}>SECT GRID</Say>
      <Say x={x0 + 0.3 * w} y={y0 + 0.42 * h} ox={x} oy={y} size={11} color={ink(0.85)}>DFNC CONFLICT</Say>
      <Say x={x0 + 0.3 * w} y={y0 + 0.42 * h + 16} ox={x} oy={y} size={11} color={ink(0.85)}>
        {`(GATE ${String(4 + (Math.floor(t * 0.25) % 6)).padStart(2, "0")})`}
      </Say>
      {notes(x0 + 0.3 * w, y0 + 0.36 * h, 6, 0.6, 3, 2, x, y)}
      {notes(x0 + 0.8 * w, y0 + 0.8 * h, 6, 0.6, 7, 3, x, y)}
    </Plane>
  );
}

function App() {
  const t = useTime();
  const sway = 0.12 * Math.sin(0.15 * t);
  const sheets = Array.from({ length: SHEETS }, (_, i) => {
    const a = i < 5 ? STEP * (i - 2) + sway : STEP * (i - 5 - 1.5) - 0.7 * sway;
    return { i, a, depth: Math.cos(a) - (i < 5 ? 0 : 0.02) };
  });
  // far to near
  sheets.sort((p, q) => p.depth - q.depth || p.i - q.i);
  return (
    <box class="screen">
      <Lines draw={room} />
      {sheets.map((s) => <Sheet key={s.i} i={s.i} a={s.a} depth={s.depth} t={t} />)}
      <Near t={t} />
    </box>
  );
}

mount(<App />);
