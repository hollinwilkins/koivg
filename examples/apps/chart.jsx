// A bar chart drawn by a JS painter (koivg's calls), from chart.json: its
// series, colors and title. Hover a bar: it's hit tested, and its value
// shown. Try: kuiapp chart.jsx --data chart.json (or kui-run)
import { mount, useData, useState, defineTag, color } from "kui";

// the bars: each a hit id (its index + 1), the hovered one lighter
defineTag("bars", ({ kvg, width, height, props: { values, max, fill, hover }, style }) => {
  const n = values.length;
  if (n === 0) return;
  const gap = 10, w = (width - gap * (n - 1)) / n;
  for (let i = 0; i < n; i++) {
    const h = (values[i] / max) * height;
    kvg.pushScope();
    kvg.setHitId(i + 1);
    kvg.setFillColor(color(i === hover ? "#ffffff" : fill));
    kvg.drawBlur(i * (w + gap), height - h, w, h, [4, 4, 0, 0]);
    kvg.popScope();
  }
}, {
  onHit: (hit, props) => props.onHover?.(hit.id === null ? -1 : hit.id - 1),
});

function App() {
  const data = useData() || { title: "No data", labels: [], values: [] };
  const [hover, setHover] = useState(-1);
  const theme = { background: "#111520", ink: "#e8ebf2", muted: "#8f98ab", fill: "#5b8cff", ...(data.theme || {}) };
  const max = Math.max(1, ...data.values);
  return (
    <box style={{ flexDirection: "column", width: "grow", height: "grow", padding: 28, gap: 14, background: theme.background,
      color: theme.ink, fontFamily: "Open Sans" }}>
      <text style={{ fontSize: 26, fontWeight: 700 }}>{data.title}</text>
      <text style={{ fontSize: 14, color: theme.muted }}>
        {hover >= 0 ? `${data.labels[hover]}: ${data.values[hover]}${data.unit || ""}` : "Hover a bar"}
      </text>
      <bars style={{ width: "grow", height: "grow" }} values={data.values} max={max} fill={theme.fill} hover={hover} onHover={setHover} />
      <box style={{ width: "grow", gap: 10 }}>
        {data.labels.map((l) => <text key={l} style={{ flex: 1, fontSize: 12, color: theme.muted, textAlign: "center" }}>{l}</text>)}
      </box>
    </box>
  );
}

mount(<App />);
