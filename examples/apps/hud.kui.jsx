// hud.kui.jsx: anchors.jsx's HUD, as the layout editor writes it: its
// panels anchored to the screen's points (display: anchor), flex and grid
// inside them, designed at 1280x720 (scale-root). anchors.jsx drives it: its
// state, and what a pick or the bag does.

import { layout, props, events, variants } from "kui/layout";

// a health or stamina bar
export const Bar = layout({
  props: props({ label: "string", value: "number", color: "color" }, { label: "Health", value: 0.72, color: "#e0524a" }),
  css: `
.bar { height: 8px; border-radius: 4px; background: #33405a; width: grow; }
.fill { height: 8px; border-radius: 4px; }
`,
  render: ({ label, value, color }) => (
    <box style={{ flexDirection: "column", gap: 3, width: "grow" }}>
      <text style={{ fontSize: 12 }}>{label}</text>
      <box class="bar">
        <box class="fill" style={{ width: percent(value), background: color }} />
      </box>
    </box>
  ),
});

// a hotbar slot (picked: blue)
export const Slot = layout({
  props: props({ item: "string", picked: "bool" }, { item: "Sword", picked: false }),
  events: events({ press: [] }),
  variants: variants({ picked: "picked" }),
  css: `
.slot { width: 44px; height: 44px; border-radius: 6px; background: #2c3a52; justify-content: center; align-items: center; }
.slot.picked { background: #3f7be0; }
`,
  render: ({ item, picked }) => (
    <box class="slot" onClick="press">
      <text style={{ fontSize: 11 }}>{item}</text>
    </box>
  ),
});

export const Hud = layout({
  props: props({ hotbar: "list<string>", items: "list<string>", picked: "number", log: "list<string>", open: "bool" }, { hotbar: ["Sword", "Bow", "Potion", "Torch", "Map", "Rope"], items: ["Sword", "Bow", "Potion", "Torch", "Map", "Rope", "Key", "Gem"], picked: 0, log: ["Entered the old mill.", "A door creaks somewhere."], open: false }),
  events: events({ pick: ["number"], toggleBag: [] }),
  css: `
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
.bag { anchor-min: 1 1; anchor-max: 1 1; pivot: 1 1; offset-min: -16px -16px; background: #3f7be0; color: #ffffff; }
.bag:hover { background: #5a90ea; }
.inventory { anchor-min: 0.2 0.15; anchor-max: 0.8 0.85; offset-min: 0 0; offset-max: 0 0;
  flex-direction: column; gap: 10px; padding: 16px; }
.items { display: grid; grid-template-columns: repeat(auto-fill, minmax(64px, 1fr)); gap: 8px; width: grow; }
.item { height: 64px; border-radius: 6px; background: #2c3a52; justify-content: center; align-items: center; }
`,
  render: ({ hotbar, items, picked, log, open }) => (
    <box class="hud">
      <box class="panel status">
        <text style={{ fontSize: 15, fontWeight: 700 }}>Wren</text>
        <Bar label="Health" value={0.72} color="#e0524a" />
        <Bar label="Stamina" value={0.45} color="#e0b84a" />
      </box>
      <box class="panel minimap">
        <text style={{ fontSize: 12, color: "#8b97ab" }}>Map</text>
      </box>
      <box class="panel objective">
        <text style={{ fontSize: 14 }}>Find the miller's key</text>
      </box>
      <box class="crosshair" />
      <box class="panel log">
        <text each={log} style={{ fontSize: 12, color: choose(last, "#ffffff", "#9aa6ba") }}>{item}</text>
      </box>
      <box class="panel hotbar">
        <Slot each={hotbar} item={item} picked={eq(index, picked)} onPress={pick(index)} />
      </box>
      <button class="bag" onClick="toggleBag">{choose(open, "Close", "Bag")}</button>
      <box class="panel inventory" if={open}>
        <text style={{ fontSize: 18, fontWeight: 700 }}>Inventory</text>
        <box class="items">
          <box each={items} class="item">
            <text style={{ fontSize: 12 }}>{item}</text>
          </box>
        </box>
      </box>
    </box>
  ),
});
