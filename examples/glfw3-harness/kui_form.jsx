// kui's text inputs, in JSX (kui-form): a small sign-up form. Controlled
// inputs (value and onChange), a check as you type, a textarea for a note
// (Enter a newline there), Enter or the button to add, and the list so far.
// Its styles are here too (addRules).
import { useState, mount, addRules } from "kui";

addRules(`
  :root {
    --accent: #2f6fd9; --ink: #1a1f29; --muted: #5b6270; --bad: #c2402f;
    background: #ebedf2; color: var(--ink); font-family: 'Open Sans'; font-size: 18px;
    flex-direction: column; padding: 32px; gap: 20px;
  }
  .card { width: grow; flex-direction: column; padding: 24px; gap: 14px; background: white; border-radius: 12px;
    box-shadow: 0px 2px 10px rgba(0, 0, 0, 0.12); }
  .title { font-size: 30px; }
  .hint { color: var(--muted); }
  .key { color: var(--accent); font-weight: 700; }
  .field { width: grow; flex-direction: column; gap: 6px; }
  .label { font-size: 15px; color: var(--muted); }
  input, textarea { width: grow; padding: 10px 12px; border-radius: 8px; border: 1px #c3c8d2; font-size: 18px;
    transition: border-color 0.15s; }
  textarea { height: 96px; }
  input:hover, textarea:hover { border: 1px #8f97a6; }
  input:focus, textarea:focus { border: 2px var(--accent); }
  input.invalid { border: 2px var(--bad); }
  .error { font-size: 15px; color: var(--bad); }
  .row { width: grow; gap: 12px; align-items: center; }
  .spacer { width: grow; }
  button { color: white; padding: 10px 18px; background: var(--accent); border-radius: 8px; transition: background 0.15s; }
  button:hover { background: #2861c0; }
  button:disabled { opacity: 0.45; }
  .entry { width: grow; padding: 10px 14px; gap: 10px; background: #f3f5f9; border-radius: 8px; }
  .entry-name { width: 160px; }
  .entry-email { color: var(--muted); }
  .entry-note { width: grow; font-size: 15px; color: var(--muted); }
`);

function Field({ label, value, onChange, onSubmit, placeholder, invalid, error, autoFocus }) {
  return (
    <box class="field">
      <text class="label">{label}</text>
      <input class={invalid ? "invalid" : ""} value={value} placeholder={placeholder} autoFocus={autoFocus}
        onChange={(e) => onChange(e.value)} onSubmit={onSubmit} />
      {invalid && <text class="error">{error}</text>}
    </box>
  );
}

function Form() {
  const [name, setName] = useState("");
  const [email, setEmail] = useState("");
  const [note, setNote] = useState("");
  const [people, setPeople] = useState([{ name: "Ada Lovelace", email: "ada@analytical.engine" }]);
  const emailBad = email.length > 0 && !/^[^@\s]+@[^@\s]+$/.test(email);
  const ready = name.trim().length > 0 && email.length > 0 && !emailBad;
  const add = () => {
    if (!ready) return;
    setPeople([...people, { name: name.trim(), email, note: note.trim() }]);
    setName("");
    setEmail("");
    setNote("");
  };
  return (
    <>
      <box class="card">
        <text class="title">Sign up</text>
        <text class="hint">Type, select with the <b>mouse</b> or <b>Shift</b>, copy and paste; <span class="key">Enter</span> adds.
          <i> Rich text: </i><u>underlined</u>, <s>struck</s>.</text>
        <Field label="Name" value={name} onChange={setName} onSubmit={add} placeholder="Grace Hopper" autoFocus />
        <Field label="Email" value={email} onChange={setEmail} onSubmit={add} placeholder="grace@navy.mil"
          invalid={emailBad} error="That doesn't look like an email address" />
        <box class="field">
          <text class="label">A note (optional; Ctrl or Cmd + Enter adds)</text>
          <textarea value={note} placeholder="Anything we should know?" onChange={(e) => setNote(e.value)} onSubmit={add} />
        </box>
        <box class="row">
          <text class="hint">{ready ? `Adding ${name.trim()}` : "Fill in both"}</text>
          <box class="spacer" />
          <button disabled={!ready} onClick={add}>Add</button>
        </box>
      </box>
      <box class="card">
        <text class="title">{people.length} signed up</text>
        {people.map((p, i) => (
          <box key={p.email + i} class="entry">
            <text class="entry-name">{p.name}</text>
            <text class="entry-email">{p.email}</text>
            {p.note && <text class="entry-note">{p.note}</text>}
          </box>
        ))}
      </box>
    </>
  );
}

mount(<Form />);
