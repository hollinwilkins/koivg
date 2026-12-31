// What the scenes share: planes in perspective (as the harness's camera
// sees them), line work painted on them (koivg's calls, in the screen's
// coordinates), text placed on them, and colors (koivg's linear values,
// CSS's sRGB).
import { defineTag } from "kui";

export const PI = Math.PI;
// the harness's camera: 50 degrees across 1024 pixels, its focal length in
// pixels (CSS's perspective: a plane d away showing unscaled is seen so
// whatever d is)
export const FOCAL = 512 / Math.tan(0.5 * 0.8726646);
const KAPPA = 0.5522847498;

// a linear color as CSS's (sRGB)
export function css([r, g, b, a = 1]) {
  const enc = (v) => {
    const c = Math.max(0, Math.min(1, v));
    return Math.round(255 * (c <= 0.0031308 ? 12.92 * c : 1.055 * Math.pow(c, 1 / 2.4) - 0.055));
  };
  return `rgba(${enc(r)}, ${enc(g)}, ${enc(b)}, ${a})`;
}

export function stroke(kvg, width, color) {
  kvg.setFill(kvg.FILL_NONE);
  kvg.setStroke(width);
  kvg.setStrokeColor(color);
}

export function fill(kvg, color) {
  kvg.setStroke(0);
  kvg.setFill(kvg.FILL_NON_ZERO);
  kvg.setFillColor(color);
}

export function rect(kvg, x0, y0, x1, y1) {
  kvg.beginPath();
  kvg.moveTo(x0, y0);
  kvg.lineTo(x1, y0);
  kvg.lineTo(x1, y1);
  kvg.lineTo(x0, y1);
  kvg.close();
  kvg.endPath();
}

export function circle(kvg, cx, cy, r) {
  const k = KAPPA * r;
  kvg.beginPath();
  kvg.moveTo(cx + r, cy);
  kvg.cubicTo(cx + r, cy + k, cx + k, cy + r, cx, cy + r);
  kvg.cubicTo(cx - k, cy + r, cx - r, cy + k, cx - r, cy);
  kvg.cubicTo(cx - r, cy - k, cx - k, cy - r, cx, cy - r);
  kvg.cubicTo(cx + k, cy - r, cx + r, cy - k, cx + r, cy);
  kvg.close();
  kvg.endPath();
}

export function line(kvg, x0, y0, x1, y1) {
  kvg.beginPath();
  kvg.moveTo(x0, y0);
  kvg.lineTo(x1, y1);
  kvg.endPath();
}

// an arc of the circle at (cx, cy) from angle a0 to a1 (clockwise, y down)
export function arc(kvg, cx, cy, r, a0, a1) {
  const span = a1 - a0;
  if (span >= 2 * PI - 1e-4) return circle(kvg, cx, cy, r);
  kvg.beginPath();
  kvg.moveTo(cx + r * Math.cos(a0), cy + r * Math.sin(a0));
  const parts = span > PI ? 2 : 1;
  for (let i = 1; i <= parts; i++) {
    const a = a0 + (span * i) / parts;
    kvg.arcTo(cx + r * Math.cos(a), cy + r * Math.sin(a), r, r, 0, false, true);
  }
  kvg.endPath();
}

// corner brackets about the box
export function brackets(kvg, x0, y0, x1, y1, l) {
  const xs = [x0, x1], ys = [y0, y1];
  for (let i = 0; i < 4; i++) {
    const x = xs[i & 1], y = ys[i >> 1];
    const dx = i & 1 ? -l : l, dy = i >> 1 ? -l : l;
    kvg.beginPath();
    kvg.moveTo(x + dx, y);
    kvg.lineTo(x, y);
    kvg.lineTo(x, y + dy);
    kvg.endPath();
  }
}

// line work: draw(kvg) in the coordinates of the box it's in, from (x, y)
// (a plane's: the screen's)
defineTag("lines", ({ kvg, props: { draw, x = 0, y = 0 } }) => {
  kvg.translate(-x, -y);
  draw(kvg);
});

// A plane: the box x, y, w by h (the screen's pixels) seen by the
// harness's camera (at the screen's center; (px, py) on it shown where it
// is, unscaled), moved by move (translate3d's: px, z toward the camera)
// and turned about (px, py) by yaw about y then pitch about x (its top
// toward the camera: CSS's rotateX turns it away), mirrored if it's seen
// from behind. Its children are placed in its box; Lines and Say take the
// screen's coordinates. stage: its stage's style (a filter, say).
export function Plane({ x, y, w, h, px, py, yaw = 0, pitch = 0, move, mirror, stage, children }) {
  const turn = `rotateX(${-pitch}rad) rotateY(${yaw}rad)${mirror ? " scaleX(-1)" : ""}`;
  return (
    <box class="stage" style={{ perspective: `${FOCAL}px`, ...stage }}>
      <box class="plane" style={{
        left: x, top: y, width: w, height: h, transformOrigin: `${px - x}px ${py - y}px`,
        transform: move ? `translate3d(${move[0]}px, ${move[1]}px, ${move[2]}px) ${turn}` : turn,
      }}>
        {children}
      </box>
    </box>
  );
}

// line work over a plane (or the screen: at its origin, ox and oy 0)
export function Lines({ draw, ox = 0, oy = 0, cls }) {
  return <lines class={cls ? `lines ${cls}` : "lines"} x={ox} y={oy} draw={draw} />;
}

// text at (x, y) on a plane whose box starts at (ox, oy), anchored there
// as koivg's anchors: "top-left", "top-right", "center", "bottom-left",
// "bottom-right", "bottom-center"
const SHIFT = {
  "top-left": "0% 0%", "top-right": "-100% 0%", center: "-50% -50%",
  "bottom-left": "0% -100%", "bottom-right": "-100% -100%", "bottom-center": "-50% -100%",
};
export function Say({ x, y, ox = 0, oy = 0, size, color, anchor = "top-left", cls, children }) {
  return (
    <text class={cls ? `say ${cls}` : "say"} style={{ left: x - ox, top: y - oy, fontSize: size, color: css(color), translate: SHIFT[anchor] }}>
      {children}
    </text>
  );
}

// the rules they need (a scene adds them)
export const RULES = `
.stage { position: absolute; left: 0px; top: 0px; width: 1024px; height: 1024px; pointer-events: none; }
.plane { position: absolute; }
.lines { position: absolute; left: 0px; top: 0px; width: 100%; height: 100%; }
.say { position: absolute; }
`;
