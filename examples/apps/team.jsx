// A team page: its people as cards, each a MemberCard (team-card.jsx).
import { mount } from "kui";
import { MemberCard } from "./team-card.jsx";

const PEOPLE = [
  { name: "Ada", role: "Renderer", lead: true },
  { name: "Grace", role: "Layout" },
  { name: "Linus", role: "Text" },
];

function Team() {
  return (
    <box style={{ flexDirection: "column", width: "grow", height: "grow", padding: 24, gap: 16, background: "#e9ecf2", color: "#1a1f29", fontFamily: "Open Sans" }}>
      <text style={{ fontSize: 24, fontWeight: 700 }}>The team</text>
      <box style={{ flexDirection: "row", gap: 12 }}>
        {PEOPLE.map((p) => <MemberCard key={p.name} name={p.name} role={p.role} lead={p.lead} />)}
      </box>
    </box>
  );
}

mount(<Team />);
