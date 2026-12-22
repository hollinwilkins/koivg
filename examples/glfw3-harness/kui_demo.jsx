// kui's demo as JSX (kui-js): the same UI as kui-demo and kui-immediate,
// written as React components and run by kuijs.h. In a window, edit and
// save this file: the scene loads it again.
import { useState, useRef, mount, bounds } from "kui";

const words = ["inbox", "report", "draft", "meeting", "invoice", "travel", "notes", "budget", "design", "review"];

const paragraph =
  "kui keeps a tree of elements, like a small DOM: tags, ids, classes and state (hover, active, focus, disabled), " +
  "styled by a CSS-like sheet with specificity, inheritance and variables. layz lays it out (this paragraph wraps " +
  "at its width) and takes the input; koivg draws it, the rounded corners, borders and shadows as blurs.";

const details =
  "This section's height eases open and shut: transition: layout animates an element's size and place however " +
  "they changed (here, by its content coming and going), and what's around it follows. width and height " +
  "transitions are CSS's: between two lengths, or two percents.";

function Header({ onAdd, say }) {
  const [open, setOpen] = useState(false);
  const toggle = () => {
    setOpen(!open);
    say(open ? "Closed the menu" : "Opened the menu");
  };
  const choose = (item) => {
    setOpen(false);
    say(`Chose ${item}`);
  };
  return (
    <box class="panel header">
      <text class="title">kui demo</text>
      <box class="spacer" />
      <button class="primary" onClick={onAdd}>Add row</button>
      <button onClick={toggle}>Menu</button>
      <box class={{ panel: true, menu: true, closed: !open }}>
        {["Open", "Duplicate", "Delete"].map((item) => (
          <button key={item} onClick={() => choose(item)}>{item}</button>
        ))}
      </box>
    </box>
  );
}

function Rows({ count, selected, onSelect }) {
  const rows = [];
  for (let i = 0; i < count; i++) {
    const classes = ["row", i % 2 === 1 && "odd", i + 1 === selected && "selected"];
    rows.push(
      <button key={i} class={classes} onClick={(e) => onSelect(i + 1, e.clicks)}>
        {`Row ${i + 1}: ${words[i % 10]} and ${words[(i * 7 + 3) % 10]}`}
      </button>
    );
  }
  return <scroll>{rows}</scroll>;
}

// a track and its knob (dragged along it): value from 0 to 1
function Slider({ value, onChange }) {
  const track = useRef(null);
  const knob = useRef(null);
  const room = () => (track.current !== null ? bounds(track.current).width - bounds(knob.current).width : 0);
  const left = Math.max(room(), 0) * value;
  return (
    <box class="track" ref={track}>
      <box
        class="knob"
        ref={knob}
        style={`left: ${left.toFixed(1)}px`}
        onDrag={(e) => room() > 0 && onChange(Math.min(Math.max(value + e.dx / room(), 0), 1))}
      />
    </box>
  );
}

function Details() {
  const [open, setOpen] = useState(false);
  return (
    <box class="details">
      <button onClick={() => setOpen(!open)}>{open ? "Hide details" : "Show details"}</button>
      <box class={open ? "details-wrap" : "details-wrap closed"}>
        <text class="details-body">{details}</text>
      </box>
    </box>
  );
}

function App() {
  const [rows, setRows] = useState(24);
  const [selected, setSelected] = useState(0);
  const [slider, setSlider] = useState(0.35);
  const [status, setStatus] = useState("Hover, click, scroll the list, Tab through the buttons and rows");
  const add = () => {
    setRows(rows + 1);
    setStatus(`Added row ${rows + 1}`);
  };
  const select = (row, clicks) => {
    setSelected(row);
    setStatus(`Selected row ${row}${clicks > 1 ? " (a double click)" : ""}`);
  };
  return (
    <>
      <Header onAdd={add} say={setStatus} />
      <box class="body">
        <box class="panel list-panel">
          <Rows count={rows} selected={selected} onSelect={select} />
        </box>
        <box class="panel side">
          <text class="heading">Styles, then layout</text>
          <text class="paragraph">{paragraph}</text>
          <Slider value={slider} onChange={setSlider} />
          <text class="value">Value: {Math.round(slider * 100)}%</text>
          <Details />
        </box>
      </box>
      <text class="status">{status}</text>
    </>
  );
}

mount(<App />);
