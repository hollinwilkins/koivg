// kui's layout, a gallery (kui-layout): a card for each of its flexbox and
// grid features, the page itself a grid. Saved, it's loaded again: change a
// card's styles and watch it.
import { mount, addRules } from "kui";

addRules(`
  :root {
    --ink: #1a1f29; --muted: #5b6270; --card: #ffffff; --a: #2f6fd9; --b: #e0773c; --c: #2aa39a; --d: #8f63d9;
    background: #e9ecf2; color: var(--ink); font-family: 'Open Sans'; font-size: 13px; padding: 18px;
  }
  .page { display: grid; width: grow; height: grow; gap: 14px; grid-template-columns: repeat(3, 1fr); grid-template-rows: repeat(4, 1fr); }
  .card { flex-direction: column; gap: 8px; padding: 12px; background: var(--card); border-radius: 10px;
    box-shadow: 0px 1px 6px rgba(0, 0, 0, 0.1); }
  .title { font-size: 15px; font-weight: 700; }
  .note { color: var(--muted); font-size: 11px; }
  .demo { width: grow; height: grow; background: #f3f5f9; border-radius: 6px; padding: 6px; }
  .chip { padding: 3px 7px; border-radius: 5px; color: white; background: var(--a); font-size: 11px; }
  .row { width: grow; gap: 6px; }
  .col { flex-direction: column; gap: 5px; }
  .cell { padding: 3px 6px; border-radius: 5px; color: white; background: var(--a); font-size: 11px; }
  .b { background: var(--b); } .c { background: var(--c); } .d { background: var(--d); }
`);

function Card({ title, note, children }) {
  return (
    <box class="card">
      <text class="title">{title}</text>
      <text class="note">{note}</text>
      {children}
    </box>
  );
}

const Chip = ({ k = "", children, style }) => <text class={`chip ${k}`} style={style}>{children}</text>;
const Cell = ({ k = "", children, style }) => <text class={`cell ${k}`} style={style}>{children}</text>;

function Grow() {
  return (
    <Card title="flex-grow weights" note="flex: 1, 2 and 3 share the row by weight (a basis of 0)">
      <box class="demo col">
        <box class="row"><Chip style={{ flex: 1 }}>1</Chip><Chip k="b" style={{ flex: 2 }}>2</Chip><Chip k="c" style={{ flex: 3 }}>3</Chip></box>
        <box class="row"><Chip style={{ flexBasis: 60 }}>basis 60</Chip><Chip k="b" style={{ flex: 1 }}>flex: 1</Chip></box>
        <box class="row"><Chip k="d" style={{ flexShrink: 0, flexBasis: 160 }}>flex-shrink: 0</Chip><Chip style={{ flexBasis: 400 }}>basis 400, shrinks</Chip></box>
      </box>
    </Card>
  );
}

function Justify() {
  const line = (j) => (
    <box class="row" style={{ justifyContent: j }}>
      <Chip>{j}</Chip><Chip k="b">b</Chip><Chip k="c">c</Chip>
    </box>
  );
  return (
    <Card title="justify-content" note="where a row's room left goes">
      <box class="demo col">{["flex-start", "center", "flex-end", "space-between", "space-around", "space-evenly"].map(line)}</box>
    </Card>
  );
}

function Align() {
  return (
    <Card title="align-items, align-self, order" note="stretch by default here; a, b, c in order -1, 1, 0">
      <box class="demo" style={{ gap: 6, alignItems: "stretch" }}>
        <Chip style={{ order: 1 }}>order 1</Chip>
        <Chip k="b" style={{ order: -1 }}>order -1</Chip>
        <Chip k="c" style={{ alignSelf: "center" }}>center</Chip>
        <Chip k="d" style={{ alignSelf: "flex-end" }}>end</Chip>
      </box>
    </Card>
  );
}

function Wrap() {
  const tags = ["layout", "grid", "flex", "wrap", "baseline", "areas", "auto-fit", "dense", "order", "gap", "stretch", "span"];
  return (
    <Card title="flex-wrap" note="lines as wide as there's room; gap 6px 8px; align-content: center">
      <box class="demo" style={{ flexWrap: "wrap", gap: "6px 8px", alignContent: "center" }}>
        {tags.map((t, i) => <Chip key={t} k={["", "b", "c", "d"][i % 4]}>{t}</Chip>)}
      </box>
    </Card>
  );
}

function Baseline() {
  return (
    <Card title="align-items: baseline" note="first baselines lined up, whatever their size">
      <box class="demo" style={{ alignItems: "baseline", gap: 10 }}>
        <text style={{ fontSize: 12 }}>small</text>
        <text style={{ fontSize: 22 }}>Medium</text>
        <text style={{ fontSize: 36 }}>Big</text>
        <box class="col" style={{ paddingTop: 10 }}><text>a box's</text><text class="note">first child's</text></box>
      </box>
    </Card>
  );
}

function Tracks() {
  return (
    <Card title="grid: tracks" note="60px 1fr 2fr; rows auto; gap 6px">
      <box class="demo" style={{ display: "grid", gridTemplateColumns: "60px 1fr 2fr", gap: 6 }}>
        <Cell>60px</Cell><Cell k="b">1fr</Cell><Cell k="c">2fr</Cell>
        <Cell k="d">auto rows</Cell><Cell>as tall as their content</Cell><Cell k="b">x</Cell>
      </box>
    </Card>
  );
}

function Spans() {
  return (
    <Card title="grid: spans and lines" note="1 / -1, span 2, -2 / -1, a row span; the rest auto-placed">
      <box class="demo" style={{ display: "grid", gridTemplateColumns: "repeat(4, 1fr)", gap: 5 }}>
        <Cell style={{ gridColumn: "1 / -1" }}>1 / -1</Cell>
        <Cell k="b" style={{ gridColumn: "span 2" }}>span 2</Cell>
        <Cell k="c" style={{ gridColumn: "-2 / -1", gridRow: "span 2" }}>-2 / -1, rows 2</Cell>
        <Cell k="d">auto</Cell><Cell>auto</Cell><Cell k="b">auto</Cell>
      </box>
    </Card>
  );
}

function Areas() {
  return (
    <Card title="grid-template-areas" note={'"head head" "side main" "side foot"'}>
      <box class="demo" style={{ display: "grid", gap: 5, gridTemplateColumns: "70px 1fr",
        gridTemplateAreas: '"head head" "side main" "side foot"' }}>
        <Cell style={{ gridArea: "head" }}>head</Cell>
        <Cell k="b" style={{ gridArea: "side" }}>side</Cell>
        <Cell k="c" style={{ gridArea: "main" }}>main</Cell>
        <Cell k="d" style={{ gridArea: "foot" }}>foot</Cell>
      </box>
    </Card>
  );
}

function AutoFill() {
  const grid = (mode) => (
    <box style={{ display: "grid", width: "grow", gap: 4, gridTemplateColumns: `repeat(${mode}, minmax(40px, 1fr))` }}>
      <Cell>1</Cell><Cell k="b">2</Cell><Cell k="c">3</Cell>
    </box>
  );
  return (
    <Card title="auto-fill vs auto-fit" note="minmax(40px, 1fr): fill keeps empty columns, fit collapses them">
      <box class="demo col"><text class="note">auto-fill</text>{grid("auto-fill")}<text class="note">auto-fit</text>{grid("auto-fit")}</box>
    </Card>
  );
}

function Dense() {
  const grid = (flow) => (
    <box style={{ display: "grid", width: "grow", gap: 4, gridTemplateColumns: "repeat(4, 1fr)", gridAutoFlow: flow }}>
      <Cell>1</Cell><Cell k="b" style={{ gridColumn: "span 3" }}>2 (span 3)</Cell>
      <Cell k="c" style={{ gridColumn: "span 2" }}>3 (span 2)</Cell><Cell k="d" style={{ gridColumn: "span 3" }}>4 (span 3)</Cell>
      <Cell>5</Cell>
    </box>
  );
  return (
    <Card title="grid-auto-flow: dense" note="row (above) leaves holes; dense (below) fills them">
      <box class="demo col">{grid("row")}{grid("row dense")}</box>
    </Card>
  );
}

function WrapColumn() {
  return (
    <Card title="a wrapping column" note="height: 100% of its box: as wide as its lines">
      <box class="demo">
        <box style={{ height: "100%", flexDirection: "column", flexWrap: "wrap", gap: "5px 8px", background: "#dfe4ee", padding: 4, borderRadius: 5 }}>
          {[1, 2, 3, 4, 5, 6, 7].map((i) => <Chip key={i} k={["", "b", "c", "d"][i % 4]}>{`item ${i}`}</Chip>)}
        </box>
      </box>
    </Card>
  );
}

function Cells() {
  return (
    <Card title="justify-items, justify-self" note="stretch by default; start, center, end of their cells">
      <box class="demo" style={{ display: "grid", gridTemplateColumns: "1fr 1fr", gap: 5 }}>
        <Cell>stretch</Cell>
        <Cell k="b" style={{ justifySelf: "start" }}>start</Cell>
        <Cell k="c" style={{ justifySelf: "center" }}>center</Cell>
        <Cell k="d" style={{ justifySelf: "end", alignSelf: "end" }}>end</Cell>
      </box>
    </Card>
  );
}

function Gallery() {
  return (
    <box class="page">
      <Grow /><Justify /><Align />
      <Wrap /><Baseline /><Tracks />
      <Spans /><Areas /><AutoFill />
      <Dense /><WrapColumn /><Cells />
    </box>
  );
}

mount(<Gallery />);
