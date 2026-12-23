// A sample: a dashboard drawn from its data (sample.json, or any JSON of
// the same shape: kuiapp sample.jsx --data yours.json, or kui-run). Edit the
// JSON while it runs: its colors, title and cards change.
import { mount, useData } from "kui";

const fallback = { title: "No data", theme: { background: "#f3f4f7", card: "#ffffff", ink: "#1a1f29", accent: "#2f6fd9" }, cards: [] };

function Card({ card, theme }) {
  return (
    <box style={{ flexDirection: "column", gap: 4, padding: 14, borderRadius: 10, background: theme.card,
      boxShadow: "0px 1px 6px rgba(0, 0, 0, 0.12)" }}>
      <text style={{ fontSize: 13, color: theme.muted || theme.ink }}>{card.label}</text>
      <text style={{ fontSize: 28, fontWeight: 700, color: card.color || theme.accent }}>{String(card.value)}</text>
    </box>
  );
}

function App() {
  const data = useData() || fallback;
  const theme = { ...fallback.theme, ...(data.theme || {}) };
  return (
    <box style={{ flexDirection: "column", width: "grow", height: "grow", gap: 16, padding: 24, background: theme.background,
      color: theme.ink, fontFamily: "Open Sans" }}>
      <text style={{ fontSize: 30, fontWeight: 700 }}>{data.title || fallback.title}</text>
      <box style={{ display: "grid", width: "grow", gap: 12, gridTemplateColumns: "repeat(auto-fill, minmax(160px, 1fr))" }}>
        {(data.cards || []).map((card) => <Card key={card.label} card={card} theme={theme} />)}
      </box>
    </box>
  );
}

mount(<App />);
