// An invoice from invoice.json: a grid of its lines (named areas for the
// header), its totals computed, its currency and colors the data's.
import { mount, useData } from "kui";

function App() {
  const d = useData() || { lines: [] };
  const money = (n) => `${d.currency || "$"}${n.toFixed(2)}`;
  const subtotal = d.lines.reduce((s, l) => s + l.qty * l.price, 0);
  const tax = subtotal * (d.tax || 0);
  const accent = d.accent || "#2f6fd9";
  const cell = { fontSize: 13, padding: "6px 0" };
  return (
    <box style={{ flexDirection: "column", width: "grow", height: "grow", padding: 32, background: "#f3f4f7", fontFamily: "Open Sans",
      color: "#1a1f29", alignItems: "center" }}>
      <box style={{ display: "grid", width: 620, gap: "6px 16px", padding: 28, borderRadius: 12, background: "#ffffff",
        boxShadow: "0px 2px 10px rgba(0, 0, 0, 0.1)", gridTemplateColumns: "1fr 60px 90px 90px",
        gridTemplateAreas: '"from from to to"' }}>
        <box style={{ gridArea: "from", flexDirection: "column", gap: 2 }}>
          <text style={{ fontSize: 26, fontWeight: 700, color: accent }}>Invoice</text>
          <text style={{ fontSize: 12, color: "#5b6270" }}>{`${d.number || ""} · ${d.date || ""}`}</text>
        </box>
        <box style={{ gridArea: "to", flexDirection: "column", alignItems: "end", gap: 2 }}>
          <text style={{ fontSize: 14, fontWeight: 700 }}>{d.to || ""}</text>
          <text style={{ fontSize: 12, color: "#5b6270" }}>{d.address || ""}</text>
        </box>
        <box style={{ gridColumn: "1 / -1", height: 2, background: accent }} />
        {["Item", "Qty", "Price", "Amount"].map((h, i) => (
          <text key={h} style={{ ...cell, fontWeight: 700, justifySelf: i === 0 ? "start" : "end" }}>{h}</text>
        ))}
        {d.lines.flatMap((l) => [
          <text key={`${l.item}:a`} style={cell}>{l.item}</text>,
          <text key={`${l.item}:b`} style={{ ...cell, justifySelf: "end" }}>{String(l.qty)}</text>,
          <text key={`${l.item}:c`} style={{ ...cell, justifySelf: "end" }}>{money(l.price)}</text>,
          <text key={`${l.item}:d`} style={{ ...cell, justifySelf: "end" }}>{money(l.qty * l.price)}</text>,
        ])}
        <box style={{ gridColumn: "1 / -1", height: 1, background: "#d7dbe3" }} />
        <text style={{ ...cell, gridColumn: "3", justifySelf: "end", color: "#5b6270" }}>Subtotal</text>
        <text style={{ ...cell, justifySelf: "end" }}>{money(subtotal)}</text>
        <text style={{ ...cell, gridColumn: "3", justifySelf: "end", color: "#5b6270" }}>{`Tax ${Math.round((d.tax || 0) * 100)}%`}</text>
        <text style={{ ...cell, justifySelf: "end" }}>{money(tax)}</text>
        <text style={{ ...cell, gridColumn: "3", justifySelf: "end", fontWeight: 700 }}>Total</text>
        <text style={{ ...cell, justifySelf: "end", fontWeight: 700, color: accent }}>{money(subtotal + tax)}</text>
      </box>
    </box>
  );
}

mount(<App />);
