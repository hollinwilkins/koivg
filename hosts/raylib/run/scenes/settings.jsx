// A settings panel: inputs, selects and toggles kept in state, the panel's
// look from settings.json (its accent, its options). Everything here is
// interactive: type, pick, click.
import { mount, useData, useState } from "kui";

function Toggle({ on, onChange, accent }) {
  return (
    <box onClick={() => onChange(!on)} style={{ width: 40, height: 22, padding: 3, borderRadius: 11, background: on ? accent : "#c3c8d2",
      justifyContent: on ? "flex-end" : "flex-start", transition: "background 0.15s" }}>
      <box style={{ width: 16, height: 16, borderRadius: 8, background: "#ffffff" }} />
    </box>
  );
}

function Row({ label, note, children }) {
  return (
    <box style={{ width: "grow", alignItems: "center", gap: 16, padding: "12px 0" }}>
      <box style={{ flexDirection: "column", flex: 1, gap: 2 }}>
        <text style={{ fontSize: 14 }}>{label}</text>
        {note && <text style={{ fontSize: 12, color: "#5b6270", width: "grow" }}>{note}</text>}
      </box>
      {children}
    </box>
  );
}

function App() {
  const d = useData() || {};
  const accent = d.accent || "#2f6fd9";
  const [name, setName] = useState(d.name || "");
  const [theme, setTheme] = useState((d.themes || ["Light"])[0]);
  const [vsync, setVsync] = useState(true);
  const [hybrid, setHybrid] = useState(true);
  return (
    <box style={{ width: "grow", height: "grow", padding: 32, background: "#e9ecf2", fontFamily: "Open Sans", color: "#1a1f29",
      justifyContent: "center", alignItems: "start" }}>
      <box style={{ flexDirection: "column", width: 520, padding: 24, borderRadius: 12, background: "#ffffff",
        boxShadow: "0px 2px 10px rgba(0, 0, 0, 0.1)" }}>
        <text style={{ fontSize: 22, fontWeight: 700, paddingBottom: 8 }}>{d.title || "Settings"}</text>
        <Row label="Project name">
          <input value={name} placeholder="Untitled" onChange={(e) => setName(e.value)}
            style={{ width: 200, padding: "6px 8px", borderRadius: 6, border: "1px #c3c8d2" }} />
        </Row>
        <Row label="Theme" note="The editor's colors">
          <select value={theme} onChange={(e) => setTheme(e.value)}
            style={{ width: 200, padding: "6px 28px 6px 10px", borderRadius: 6, border: "1px #c3c8d2" }}>
            {(d.themes || ["Light"]).map((t) => <option key={t}>{t}</option>)}
          </select>
        </Row>
        <Row label="Vertical sync" note="Wait for the display between frames">
          <Toggle on={vsync} onChange={setVsync} accent={accent} />
        </Row>
        <Row label="Hybrid backend" note="Draw on the GPU from the CPU's front end">
          <Toggle on={hybrid} onChange={setHybrid} accent={accent} />
        </Row>
        <text style={{ fontSize: 12, color: "#5b6270", paddingTop: 8 }}>
          {`${name || "Untitled"} · ${theme} · vsync ${vsync ? "on" : "off"} · ${hybrid ? "hybrid" : "GPU"}`}
        </text>
      </box>
    </box>
  );
}

mount(<App />);
