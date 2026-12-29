// A person's card for team.jsx: their name, role and, for a lead, a badge.
// In the editor, select a card on team.jsx's canvas and Edit component to
// edit it here while the team page runs.
export function MemberCard({ name, role, lead }) {
  return (
    <box style={{ flexDirection: "column", gap: 4, padding: 12, borderRadius: 8, background: "#ffffff", width: 140 }}>
      <text style={{ fontSize: 15, fontWeight: 700 }}>{name}</text>
      <text style={{ fontSize: 12, color: "#5b6270" }}>{role}</text>
      {lead && <text style={{ fontSize: 11, color: "white", background: "#2f6fd9", padding: "2px 6px", borderRadius: 4 }}>Lead</text>}
    </box>
  );
}
