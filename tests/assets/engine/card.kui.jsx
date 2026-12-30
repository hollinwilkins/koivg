// engine_tests' layout: a square of the player's color (its width the
// panel's size), set green when clicked; a small button raising poke(7)
import { layout, props, events, hosts } from "kui/layout";

export const Card = layout({
  props: props({ size: "number" }, { size: 40 }),
  events: events({ poke: ["number"] }),
  hosts: hosts(["player"]),
  css: `
.card { padding: 10px; align-items: start; }
.paint { height: 40px; padding: 0; border: none; border-radius: 0; }
.poke { width: 10px; height: 10px; padding: 0; border: none; border-radius: 0; background: #ffffff; }
`,
  render: ({ size }) => (
    <box class="card">
      <button class="paint" onClick={set(player.color, "#00ff00")} style={{ width: px(size), background: player.color }} />
      <button class="poke" onClick={poke(7)} />
    </box>
  ),
});
