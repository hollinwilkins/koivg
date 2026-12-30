// engine_tests' app: a 40 px square at (10, 10) in a box over the whole
// texture (pointer-events: none: past the square the engine's), red;
// clicked, green; its data's color over both
import { mount, useData, useState } from "kui";

function App() {
  const data = useData();
  const [on, setOn] = useState(false);
  const color = data && data.color ? data.color : on ? "#00ff00" : "#ff0000";
  return (
    <box style={{ width: "grow", height: "grow", padding: 10, pointerEvents: "none" }}>
      <button id="square" onClick={() => setOn(!on)}
        style={{ width: 40, height: 40, padding: 0, border: "none", borderRadius: 0, background: color, cursor: "pointer", pointerEvents: "auto" }} />
    </box>
  );
}

mount(<App />);
