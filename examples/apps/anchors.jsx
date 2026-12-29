// A game's HUD laid out by anchors (display: anchor, Unity UGUI's
// RectTransform): each panel pinned to a point of the screen (its pivot at
// its anchor, moved by its offset) or stretched between two (plus its
// offsets), so it keeps its place as the window resizes; flex rows and
// columns inside them, and a grid. Designed at 1280x720 (scale-root:
// between its width's and its height's, as Unity's CanvasScaler), so it's
// the same HUD at any window size, scaled. The HUD is a layout file
// (hud.kui.jsx, the layout editor's): this app holds its state and does
// what its events ask. Click a hotbar slot to pick it; the bag opens the
// inventory, stretched over the middle.
import { mount, useState } from "kui";
import { Hud } from "./hud.kui.jsx";

const ITEMS = ["Sword", "Bow", "Potion", "Torch", "Map", "Rope", "Key", "Gem", "Bread", "Shield", "Scroll", "Ring"];

function App() {
  const [picked, setPicked] = useState(0);
  const [open, setOpen] = useState(false);
  const [log, setLog] = useState(["Entered the old mill.", "A door creaks somewhere."]);
  const pick = (i) => { setPicked(i); setLog([...log.slice(-3), "Picked the " + ITEMS[i].toLowerCase() + "."]); };
  return (
    <Hud hotbar={ITEMS.slice(0, 6)} items={ITEMS} picked={picked} log={log} open={open}
      onPick={pick} onToggleBag={() => setOpen(!open)} />
  );
}

mount(<App />);
