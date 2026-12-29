// CSS transforms in kui (drawing and input, not layout): 2D ones (rotate,
// scale, skew, translate) and 3D ones in their parent's perspective
// (rotateX, rotateY, rotate3d, translateZ), each about its
// transform-origin. Click the card to turn it over: its faces are anchored
// over each other, the back turned half round about its center (an
// anchored child's origin is its pivot, its top left, unless it's set),
// both backface-visibility: hidden, so the face toward you shows. Clicks
// land where things are drawn.
import { mount, addRules, useState } from "kui";

addRules(`
:root { background: #eef1f6; color: #1a1f29; font-family: "Open Sans"; }
.page { width: grow; height: grow; flex-direction: column; padding: 28px; gap: 22px; }
.row { gap: 28px; align-items: center; }
.label { font-size: 13px; color: #5b6270; width: 120px; }
.tile { width: 90px; height: 60px; border-radius: 8px; background: #3f7be0; color: #ffffff; justify-content: center; align-items: center; }
.tile:hover { background: #2f63c0; }
.stage { gap: 28px; padding: 10px; perspective: 600px; }
.card { display: anchor; width: 160px; height: 100px; }
.face { anchor-max: 1 1; border-radius: 10px; justify-content: center; align-items: center; backface-visibility: hidden; }
.front { background: #2b3a55; color: #ffffff; }
.back { background: #e0b84a; color: #1a1f29; transform: rotateY(180deg); transform-origin: center; }
.turned { transform: rotateY(180deg); transform-origin: center; }
`);

function Tile({ label, transform, origin }) {
  const [hits, setHits] = useState(0);
  return (
    <box class="tile" style={{ transform, transformOrigin: origin || "center" }} onClick={() => setHits(hits + 1)}>
      <text style={{ fontSize: 12 }}>{hits > 0 ? label + " " + hits : label}</text>
    </box>
  );
}

function App() {
  const [over, setOver] = useState(false);
  return (
    <box class="page">
      <box class="row">
        <text class="label">2D</text>
        <Tile label="rotate" transform="rotate(15deg)" />
        <Tile label="scale" transform="scale(1.2, 0.8)" />
        <Tile label="skew" transform="skewX(-15deg)" />
        <Tile label="corner" transform="rotate(-20deg)" origin="left top" />
        <Tile label="moved" transform="translate(10px, -6px) rotate(8deg)" />
      </box>
      <box class="row stage">
        <text class="label">3D</text>
        <Tile label="rotateX" transform="rotateX(45deg)" />
        <Tile label="rotateY" transform="rotateY(50deg)" />
        <Tile label="rotate3d" transform="rotate3d(1, 1, 0, 40deg)" />
        <Tile label="closer" transform="translateZ(80px)" />
        <Tile label="hinge" transform="rotateY(-60deg)" origin="left" />
      </box>
      <box class="row stage">
        <text class="label">Turn over</text>
        <box class={over ? "card turned" : "card"} onClick={() => setOver(!over)}>
          <box class="face front"><text style={{ fontSize: 15 }}>Front: click me</text></box>
          <box class="face back"><text style={{ fontSize: 15 }}>The back</text></box>
        </box>
      </box>
    </box>
  );
}

mount(<App />);
