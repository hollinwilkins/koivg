// A game's HUD laid out by anchors (display: anchor, Unity UGUI's
// RectTransform): each panel pinned to a point of the screen (its pivot at
// its anchor, moved by its offset) or stretched between two (plus its
// offsets), so it keeps its place as the window resizes. Inside them flex
// rows and columns, and a grid: modes nest. Designed at 1280x720 (its
// scale-root: its scale between its width's and its height's, as Unity's
// CanvasScaler), so it's the same HUD at any window size, scaled. Click a
// hotbar slot to pick it; I or the bag opens the inventory, stretched over
// the middle.
import { mount, addRules, useState } from "kui";

addRules(`
:root { scale-root: 1280px 720px 0.5; }
.hud { display: anchor; width: grow; height: grow; background: #1b2433; color: #e8edf5; font-family: "Open Sans"; }
.panel { background: rgba(10, 14, 22, 0.78); border-radius: 8px; padding: 10px; }
.status { offset-min: 16px 16px; flex-direction: column; gap: 6px; width: 200px; }
.minimap { anchor-min: 1 0; anchor-max: 1 0; pivot: 1 0; offset-min: -16px 16px; width: 150px; height: 150px; }
.objective { anchor-min: 0.3 0; anchor-max: 0.7 0; offset-min: 0 16px; offset-max: 0 16px; height: 40px;
  justify-content: center; align-items: center; }
.crosshair { anchor-min: 50%; anchor-max: 50%; pivot: 50%; width: 18px; height: 18px; border-radius: 9px;
  border-width: 2px; border-color: #ffffff; }
.log { anchor-min: 0 1; anchor-max: 0.4 1; pivot: 0 1; offset-min: 16px -16px; offset-max: 0 -16px;
  height: 110px; flex-direction: column; gap: 2px; }
.hotbar { anchor-min: 0.5 1; anchor-max: 0.5 1; pivot: 0.5 1; offset-min: 0 -16px; gap: 6px; }
.slot { width: 44px; height: 44px; border-radius: 6px; background: #2c3a52; justify-content: center; align-items: center; }
.slot.picked { background: #3f7be0; }
.bag { anchor-min: 1 1; anchor-max: 1 1; pivot: 1 1; offset-min: -16px -16px; background: #3f7be0; color: #ffffff; }
.bag:hover { background: #5a90ea; }
.inventory { anchor-min: 0.2 0.15; anchor-max: 0.8 0.85; offset-min: 0 0; offset-max: 0 0;
  flex-direction: column; gap: 10px; padding: 16px; }
.items { display: grid; grid-template-columns: repeat(auto-fill, minmax(64px, 1fr)); gap: 8px; width: grow; }
.item { height: 64px; border-radius: 6px; background: #2c3a52; justify-content: center; align-items: center; }
.bar { height: 8px; border-radius: 4px; background: #33405a; width: grow; }
.fill { height: 8px; border-radius: 4px; }
`);

const ITEMS = ["Sword", "Bow", "Potion", "Torch", "Map", "Rope", "Key", "Gem", "Bread", "Shield", "Scroll", "Ring"];

function Bar({ label, value, color }) {
  return (
    <box style={{ flexDirection: "column", gap: 3, width: "grow" }}>
      <text style={{ fontSize: 12 }}>{label}</text>
      <box class="bar">
        <box class="fill" style={{ width: Math.round(value * 180), background: color }} />
      </box>
    </box>
  );
}

function Hud() {
  const [picked, setPicked] = useState(0);
  const [open, setOpen] = useState(false);
  const [log, setLog] = useState(["Entered the old mill.", "A door creaks somewhere."]);
  const pick = (i) => { setPicked(i); setLog([...log.slice(-3), "Picked the " + ITEMS[i].toLowerCase() + "."]); };
  return (
    <box class="hud" onKey={(e) => { if (e.key === "I") setOpen(!open); }}>
      <box class="panel status">
        <text style={{ fontSize: 15, fontWeight: 700 }}>Wren</text>
        <Bar label="Health" value={0.72} color="#e0524a" />
        <Bar label="Stamina" value={0.45} color="#e0b84a" />
      </box>
      <box class="panel minimap"><text style={{ fontSize: 12, color: "#8b97ab" }}>Map</text></box>
      <box class="panel objective"><text style={{ fontSize: 14 }}>Find the miller's key</text></box>
      <box class="crosshair" />
      <box class="panel log">
        {log.map((line, i) => <text key={i} style={{ fontSize: 12, color: i === log.length - 1 ? "#ffffff" : "#9aa6ba" }}>{line}</text>)}
      </box>
      <box class="panel hotbar">
        {ITEMS.slice(0, 6).map((item, i) => (
          <box key={i} class={i === picked ? "slot picked" : "slot"} onClick={() => pick(i)}>
            <text style={{ fontSize: 11 }}>{item}</text>
          </box>
        ))}
      </box>
      <button class="bag" onClick={() => setOpen(!open)}>{open ? "Close" : "Bag"}</button>
      {open && (
        <box class="panel inventory">
          <text style={{ fontSize: 18, fontWeight: 700 }}>Inventory</text>
          <box class="items">
            {ITEMS.map((item, i) => <box key={i} class="item"><text style={{ fontSize: 12 }}>{item}</text></box>)}
          </box>
        </box>
      )}
    </box>
  );
}

mount(<Hud />);
