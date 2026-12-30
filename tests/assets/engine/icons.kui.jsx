// engine_tests' icons: a host's items, each's icon a sprite ({ set, sprite }:
// an engine's), in a column
import { layout, hosts } from "kui/layout";

export const Icons = layout({
  hosts: hosts(["bag"]),
  render: () => (
    <box style={{ flexDirection: "column", padding: 4 }}>
      <sprite each={bag.items} src={item.icon} />
    </box>
  ),
});
