// A dungeon crawler's screen at 320x200 (a pixel root: drawn at the largest
// whole-number scale the window holds), from UI.png's pieces in kui alone:
// the stone bottom bar, a nine-sliced log window, slots, a turning ring,
// bars bound to state, and arrow buttons that press. UI.png is a sheet's
// pieces; @sprites names them, @font-face makes its glyph sheet a font.
import { mount, addRules, useState } from "kui";

const UI = "../../tests/assets/texture-ui/UI.png";

addRules(`
@font-face {
  font-family: "UI Sheet"; src: url(${UI});
  -kui-glyph-grid: 10px 13px; -kui-glyph-origin: 770px 2px; -kui-glyph-baseline: 9px; -kui-glyph-columns: 25;
  -kui-glyph-codes: U+1D-7E, U+A0-AC, U+AE-FF;
}
@font-face { font-family: "MxPlus IBM BIOS"; src: url(../../tests/assets/fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf); }
@sprites ui {
  src: url(${UI});
  bottom: 0 288 320 72;
  window: 11 372 122 93 / 24 21 6 6 tile;
  slot: 185 293 22 20;
  ring1: 395 204 22 20; ring2: 418 204 22 20; ring3: 441 204 22 20;
  ring4: 441 225 22 20; ring5: 418 225 22 20; ring6: 395 225 22 20;
  turn: ring1 110, ring2 110, ring3 110, ring4 110, ring5 110, ring6 110;
  scroll: 328 280 16 16; potion: 352 279 13 17; sparkle: 370 277 20 19; blue-ring: 397 282 11 12;
  horseshoe: 419 282 11 12; disk: 440 282 12 12; gear: 484 280 15 15; speech: 507 279 17 17; sword: 529 278 18 18;
  track: 236 336 8 4; health: 219 336 14 4; resolve: 219 352 14 4;
  left-up: 324 228 22 20; up-up: 346 228 22 20; right-up: 368 228 22 20;
  left-down: 324 248 22 20; down-down: 346 248 22 20; right-down: 368 248 22 20;
}
:root { -kui-pixel-root: 320px 200px; background: #000000; color: #c8c8c8; font-family: "MxPlus IBM BIOS"; font-size: 8px; }
.log { position: absolute; left: 2px; top: 2px; width: 206px; height: 124px; border-image: sprite(ui, window) fill;
  flex-direction: column; padding: 26px 8px 6px 8px; gap: 0px; }
.title { position: absolute; left: 9px; top: 6px; font-family: "UI Sheet"; font-size: 13px; }
.line { font-family: "UI Sheet"; font-size: 13px; }
.line.new { font-family: "MxPlus IBM BIOS"; font-size: 8px; color: #ffd36b; }
.bag { position: absolute; left: 212px; top: 6px; width: 104px; flex-direction: row; flex-wrap: wrap; gap: 2px; }
.cell { width: 22px; height: 20px; background-image: sprite(ui, slot); background-repeat: no-repeat;
  justify-content: center; align-items: center; }
.cell:hover { background: #3a3530; }
.caption { position: absolute; left: 214px; top: 96px; width: 104px; font-family: "UI Sheet"; font-size: 13px; }
.bottom { position: absolute; left: 0px; top: 128px; width: 320px; height: 72px; background-image: sprite(ui, bottom); background-repeat: no-repeat; }
.name { position: absolute; left: 187px; top: 27px; font-family: "UI Sheet"; font-size: 13px; }
.bar { position: absolute; left: 219px; width: 25px; height: 4px; }
.pad { position: absolute; width: 22px; height: 20px; padding: 0px; background: transparent; border-radius: 0px; }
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

function Pad({ cls, x, y, onClick }) {
  return <button class={"pad " + cls} style={{ left: x, top: y }} onClick={onClick} />;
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
    <box>
      <box class="log">
        {log.map((line, i) => <text key={i} class={i === log.length - 1 ? "line new" : "line"}>{line}</text>)}
      </box>
      <text class="title">DUNGEON LOG</text>
      <box class="bag">
        {ITEMS.map((item, i) => (
          <box key={i} class="cell" onClick={() => use(item)}>
            {item === "turn" ? <sprite set="ui" animation="turn" playing={true} /> : <sprite set="ui" name={item} />}
          </box>
        ))}
      </box>
      <text class="caption">{"Steps: " + steps}</text>
      <box class="bottom">
        <text class="name">DUNCAN</text>
        <bar class="bar" style={{ top: 48 }} track="sprite(ui, track)" fill="sprite(ui, health)" value={health} />
        <bar class="bar" style={{ top: 64 }} track="sprite(ui, track)" fill="sprite(ui, resolve)" value={resolve} />
        <Pad cls="left" x={251} y={30} onClick={() => turn(-1)} />
        <Pad cls="up" x={273} y={30} onClick={() => step(1)} />
        <Pad cls="right" x={295} y={30} onClick={() => turn(1)} />
        <Pad cls="back-left" x={251} y={50} onClick={() => turn(-1)} />
        <Pad cls="back" x={273} y={50} onClick={() => step(-1)} />
        <Pad cls="back-right" x={295} y={50} onClick={() => turn(1)} />
      </box>
    </box>
  );
}

mount(<Crawler />);
