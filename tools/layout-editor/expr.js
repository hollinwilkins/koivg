// Expressions as the layout format writes them, from JS's values: what the
// editor's widgets make (kuilayout.h reads them back).
export const isIdent = (k) => /^[A-Za-z_$][A-Za-z0-9_$]*$/.test(k);

export function toExpr(v) {
  if (v === undefined || v === null) return "null";
  if (typeof v === "string") return JSON.stringify(v);
  if (typeof v === "number" || typeof v === "boolean") return String(v);
  if (Array.isArray(v)) return "[" + v.map(toExpr).join(", ") + "]";
  const keys = Object.keys(v);
  if (keys.length === 0) return "{}";
  return "{ " + keys.map((k) => (isIdent(k) ? k : JSON.stringify(k)) + ": " + toExpr(v[k])).join(", ") + " }";
}

// an object's members ([key, expression]) as an object's expression
export function membersExpr(members) {
  if (members.length === 0) return "{}";
  return "{ " + members.map(([k, e]) => (isIdent(k) ? k : JSON.stringify(k)) + ": " + e).join(", ") + " }";
}

// a list's names ("a, b") as an array of strings, and back
export const namesOf = (text) => text.split(",").map((s) => s.trim()).filter((s) => s !== "");
export const namesText = (list) => (list || []).join(", ");

export const COLOR = /^#([0-9a-fA-F]{3}|[0-9a-fA-F]{4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/;
export const TYPES = ["string", "number", "bool", "color", "image", "list<string>", "list<number>"];
