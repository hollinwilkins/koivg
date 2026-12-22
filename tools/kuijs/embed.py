#!/usr/bin/env python3
# runtime.js into kuijs.h (between its "---- runtime.js" markers), as a C
# string: run after editing runtime.js.
import os

here = os.path.dirname(os.path.abspath(__file__))
header = os.path.join(here, "..", "..", "kuijs.h")
js = open(os.path.join(here, "runtime.js")).read()
start = "// ---- runtime.js (made by tools/kuijs/embed.py: edit runtime.js) ----\n"
end = "// ---- end of runtime.js ----\n"
text = open(header).read()
a = text.index(start) + len(start)
b = text.index(end)
lines = []
for line in js.split("\n"):
    esc = line.replace("\\", "\\\\").replace('"', '\\"')
    lines.append('    "%s\\n"' % esc)
body = "static const char kuijs__runtime_js[] =\n" + "\n".join(lines) + ";\n"
open(header, "w").write(text[:a] + body + text[b:])
