// Pixel fonts: a dungeon crawler's status panel in three of them, on their
// pixel grid (image-rendering: pixelated), every glyph pixel a whole number
// of screen pixels. MxPlus IBM BIOS is a font with bitmap strikes, 5by7 an
// outline font drawn on its grid, and UI.png's glyph sheet is built into a
// color font (its glyphs' shadows kept) by @font-face.
import { mount, addRules, useState } from "kui";

addRules(`
@font-face { font-family: "MxPlus IBM BIOS"; src: url(../../tests/assets/fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf); }
@font-face { font-family: "5by7"; src: url(../../tests/assets/fonts/5by7/5by7.ttf); }
@font-face {
  font-family: "UI Sheet"; src: url(../../tests/assets/texture-ui/UI.png);
  -kui-glyph-grid: 10px 13px; -kui-glyph-origin: 770px 2px; -kui-glyph-baseline: 9px; -kui-glyph-columns: 25;
  -kui-glyph-codes: U+1D-7E, U+A0-AC, U+AE-FF;
}
.screen { width: grow; height: grow; padding: 24px; gap: 20px; flex-direction: column; background: #14121c; image-rendering: pixelated; }
.panel { flex-direction: column; gap: 10px; padding: 16px; background: #2a2533; border: 4px solid #5b5068; }
.title { font-family: "UI Sheet"; font-size: 39px; }
.row { flex-direction: row; gap: 24px; align-items: baseline; }
.bios { font-family: "MxPlus IBM BIOS"; font-size: 16px; color: #c7f0a0; }
.bios.big { font-size: 32px; color: #ffd36b; }
.dots { font-family: "5by7"; font-size: 20px; color: #ff9b5e; }
.dots.small { font-size: 10px; color: #8fb8ff; }
.label { width: 64px; }
.sheet { font-family: "UI Sheet"; font-size: 26px; }
.smooth { image-rendering: auto; font-family: "5by7"; font-size: 21px; color: #888; }
button { font-family: "MxPlus IBM BIOS"; font-size: 16px; background: #5b5068; color: #fff; border-radius: 0px; padding: 8px 12px; }
button:hover { background: #7a6c8a; }
`);

function Bar({ label, value, color }) {
  return (
    <box class="row" style={{ alignItems: "center" }}>
      <text class="dots small label">{label}</text>
      <box style={{ width: 160, height: 12, background: "#14121c", border: "2px solid #5b5068" }}>
        <box style={{ width: Math.round(156 * value), height: 8, background: color }} />
      </box>
    </box>
  );
}

function Panel() {
  const [hp, setHp] = useState(0.7);
  return (
    <box class="screen">
      <text class="title">DUNCAN, LEVEL 3</text>
      <box class="panel">
        <text class="bios big">HP {Math.round(hp * 40)}/40</text>
        <Bar label="HEALTH" value={hp} color="#d9534f" />
        <Bar label="RESOLVE" value={0.45} color="#5bc0de" />
        <box class="row">
          <button onClick={() => setHp(Math.max(0, hp - 0.1))}>HIT</button>
          <button onClick={() => setHp(Math.min(1, hp + 0.1))}>HEAL</button>
        </box>
      </box>
      <box class="panel">
        <text class="bios">{"C:\\DUNGEON> look"}</text>
        <text class="dots">A cold stone corridor. Torches flicker.</text>
        <text class="sheet">Gold: 120  {"{"}Ring of Ice{"}"}  Potion x2!</text>
        <text class="smooth">5by7 off the grid, smoothed, for comparison</text>
      </box>
    </box>
  );
}

mount(<Panel />);
