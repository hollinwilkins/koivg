// engine_tests' app: a 40 px square at (10, 10) in a 60 px box, red;
// clicked, green; its data's color over both
import { mount, useData, useState } from "kui";

function App() {
  const data = useData();
  const [on, setOn] = useState(false);
  const color = data && data.color ? data.color : on ? "#00ff00" : "#ff0000";
  return (
    <box style={{ padding: 10 }}>
      <button id="square" onClick={() => setOn(!on)}
        style={{ width: 40, height: 40, padding: 0, border: "none", borderRadius: 0, background: color, cursor: "pointer" }} />
    </box>
  );
}

mount(<App />);
