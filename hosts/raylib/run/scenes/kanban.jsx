// A kanban board from kanban.json: its columns (a grid, as many as there
// are) and their cards (tags wrapping, a color each). Click a card to move
// it to the next column (the data's left as it is).
import { mount, useData, useState } from "kui";

const TAGS = { bug: "#e05a4f", feature: "#2f6fd9", chore: "#8f98ab", design: "#8f63d9" };

function Card({ card, onClick }) {
  return (
    <box onClick={onClick} style={{ flexDirection: "column", width: "grow", gap: 8, padding: 12, borderRadius: 8, background: "#ffffff",
      boxShadow: "0px 1px 4px rgba(0, 0, 0, 0.12)" }}>
      <text style={{ width: "grow", fontSize: 14 }}>{card.title}</text>
      <box style={{ width: "grow", flexWrap: "wrap", gap: 4 }}>
        {(card.tags || []).map((t) => (
          <text key={t} style={{ fontSize: 11, color: "white", padding: "2px 6px", borderRadius: 4, background: TAGS[t] || "#5b6270" }}>{t}</text>
        ))}
      </box>
    </box>
  );
}

function App() {
  const data = useData() || { columns: [] };
  // (moves made here, over the data's)
  const [moved, setMoved] = useState({});
  const columns = data.columns.map((c) => ({ ...c, cards: [] }));
  data.columns.forEach((c, i) => c.cards.forEach((card) => {
    const to = moved[card.title] ?? i;
    columns[Math.min(to, columns.length - 1)].cards.push(card);
  }));
  const move = (card, from) => setMoved({ ...moved, [card.title]: (from + 1) % columns.length });
  return (
    <box style={{ flexDirection: "column", width: "grow", height: "grow", padding: 24, gap: 16, background: "#e9ecf2",
      color: "#1a1f29", fontFamily: "Open Sans" }}>
      <text style={{ fontSize: 24, fontWeight: 700 }}>{data.title || "Board"}</text>
      <box style={{ display: "grid", width: "grow", height: "grow", gap: 14, gridTemplateColumns: `repeat(${Math.max(1, columns.length)}, 1fr)`,
        alignItems: "start" }}>
        {columns.map((col, i) => (
          <box key={col.name} style={{ flexDirection: "column", gap: 10, padding: 12, borderRadius: 10, background: "#dde2eb" }}>
            <box style={{ width: "grow", alignItems: "baseline", gap: 8 }}>
              <text style={{ fontSize: 15, fontWeight: 700 }}>{col.name}</text>
              <text style={{ fontSize: 12, color: "#5b6270" }}>{String(col.cards.length)}</text>
            </box>
            {col.cards.map((card) => <Card key={card.title} card={card} onClick={() => move(card, i)} />)}
          </box>
        ))}
      </box>
    </box>
  );
}

mount(<App />);
