// A dungeon crawler's screen at 320x200 (a pixel root: drawn at the largest
// whole-number scale the window holds), from UI.png's pieces in kui alone:
// the stone bottom bar, a nine-sliced log window, slots, a turning ring,
// bars bound to state, and arrow buttons that press, laid out by anchors
// (display: -kui-anchor, Unity UGUI's RectTransform: each panel pinned to
// a corner or an edge of the screen or its parent, the bottom bar stretched
// across it; the slots and the arrows in grids, the log's lines a column).
// UI.png is a sheet's
// pieces, named in UI.json (an Aseprite export: its frames, the ring's
// "turn" tag, the window's nine-slice); @sprites loads them, @font-face
// makes its glyph sheet a font.
import { mount, addRules, useState } from "kui";

const UI = "../../tests/assets/texture-ui/UI.png";
const UI_SHEET = "../../tests/assets/texture-ui/UI.json";

addRules(`
@font-face {
  font-family: "UI Sheet"; src: url(${UI});
  -kui-glyph-grid: 10px 13px; -kui-glyph-origin: 770px 2px; -kui-glyph-baseline: 9px; -kui-glyph-columns: 25;
  -kui-glyph-codes: U+1D-7E, U+A0-AC, U+AE-FF;
}
@font-face { font-family: "MxPlus IBM BIOS"; src: url(../../tests/assets/fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf); }
@sprites ui {
  src: url(${UI});
  aseprite: url(${UI_SHEET});
}
:root { -kui-pixel-root: 320px 200px; background: #000000; color: #c8c8c8; font-family: "MxPlus IBM BIOS"; font-size: 8px; }
.screen { display: -kui-anchor; width: 320px; height: 200px; }
.log { display: -kui-anchor; -kui-offset-min: 2px 2px; width: 206px; height: 124px; border-image: sprite(ui, window) fill; }
.title { -kui-offset-min: 7px 4px; font-family: "UI Sheet"; font-size: 13px; }
.lines { -kui-anchor-max: 1 0; -kui-offset-min: 8px 26px; -kui-offset-max: -8px 26px; flex-direction: column; }
.line { font-family: "UI Sheet"; font-size: 13px; }
.line.new { font-family: "MxPlus IBM BIOS"; font-size: 8px; color: #ffd36b; }
.side { display: -kui-anchor; -kui-anchor-min: 1 0; -kui-anchor-max: 1 0; -kui-pivot: 1 0; -kui-offset-min: -4px 6px;
  width: 104px; height: 120px; }
.bag { display: grid; grid-template-columns: repeat(4, 22px); grid-auto-rows: 20px; gap: 2px; }
.cell { background-image: sprite(ui, slot); background-repeat: no-repeat; justify-content: center; align-items: center; }
.cell:hover { background: #3a3530; }
.caption { -kui-offset-min: 2px 90px; font-family: "UI Sheet"; font-size: 13px; }
.bottom { display: -kui-anchor; -kui-anchor-min: 0 1; -kui-anchor-max: 1 1; -kui-pivot: 0 1; height: 72px;
  background-image: sprite(ui, bottom); background-repeat: no-repeat; }
.name { -kui-offset-min: 187px 27px; font-family: "UI Sheet"; font-size: 13px; }
.bar { width: 25px; height: 4px; }
.health { -kui-offset-min: 219px 48px; }
.resolve { -kui-offset-min: 219px 64px; }
.pads { display: grid; -kui-anchor-min: 1 0; -kui-anchor-max: 1 0; -kui-pivot: 1 0; -kui-offset-min: -3px 30px;
  grid-template-columns: repeat(3, 22px); grid-template-rows: repeat(2, 20px); }
.pad { padding: 0px; background: transparent; border-radius: 0px; }
.pad:hover { background: transparent; }
.pad:focus { border-width: 0px; }
.pad.left:active { background-image: sprite(ui, left-up); }
.pad.up:active { background-image: sprite(ui, up-up); }
.pad.right:active { background-image: sprite(ui, right-up); }
.pad.back-left:active { background-image: sprite(ui, left-down); }
.pad.back:active { background-image: sprite(ui, down-down); }
.pad.back-right:active { background-image: sprite(ui, right-down); }
`);

const ITEMS = ["turn", "potion", "scroll", "sword", "blue-ring", "gear", "disk", "speech", "sparkle", "horseshoe", "turn", "potion"];
const FACING = ["north", "east", "south", "west"];

function Pad({ cls, onClick }) {
  return <button class={"pad " + cls} onClick={onClick} />;
}

function Crawler() {
  const [health, setHealth] = useState(0.56);
  const [resolve, setResolve] = useState(0.56);
  const [facing, setFacing] = useState(0);
  const [steps, setSteps] = useState(0);
  const [log, setLog] = useState(["You wake in a cold stone hall.", "Torches gutter in the dark."]);
  const say = (line) => setLog([...log.slice(-7), line]);
  const turn = (d) => { const f = (facing + d + 4) % 4; setFacing(f); say("You turn to face " + FACING[f] + "."); };
  const step = (d) => { setSteps(steps + d); say(d > 0 ? "You step " + FACING[facing] + "." : "You step back."); };
  const use = (item) => {
    if (item === "potion") { setHealth(Math.min(1, health + 0.2)); say("The potion warms you."); }
    else if (item === "sword") { setResolve(Math.max(0, resolve - 0.15)); say("You swing at the shadows."); }
    else say("The " + item.replace("-", " ") + " does nothing.");
  };
  return (
    <box class="screen">
      <box class="log">
        <text class="title">DUNGEON LOG</text>
        <box class="lines">
          {log.map((line, i) => <text key={i} class={i === log.length - 1 ? "line new" : "line"}>{line}</text>)}
        </box>
      </box>
      <box class="side">
        <box class="bag">
          {ITEMS.map((item, i) => (
            <box key={i} class="cell" onClick={() => use(item)}>
              {item === "turn" ? <sprite set="ui" animation="turn" playing={true} /> : <sprite set="ui" name={item} />}
            </box>
          ))}
        </box>
        <text class="caption">{"Steps: " + steps}</text>
      </box>
      <box class="bottom">
        <text class="name">DUNCAN</text>
        <bar class="bar health" track="sprite(ui, track)" fill="sprite(ui, health)" value={health} />
        <bar class="bar resolve" track="sprite(ui, track)" fill="sprite(ui, resolve)" value={resolve} />
        <box class="pads">
          <Pad cls="left" onClick={() => turn(-1)} />
          <Pad cls="up" onClick={() => step(1)} />
          <Pad cls="right" onClick={() => turn(1)} />
          <Pad cls="back-left" onClick={() => turn(-1)} />
          <Pad cls="back" onClick={() => step(-1)} />
          <Pad cls="back-right" onClick={() => turn(1)} />
        </box>
      </box>
    </box>
  );
}

mount(<Crawler />);
