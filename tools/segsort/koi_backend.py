# koi C backend for kernel_generator.py: translates the WGSL the generator
# emits (a small, regular subset) into koi C kernels.
#
# What it understands: module-scope `override`/`const` u32 constants (and
# function-scope `const`), which become literals; storage bindings, which
# become pointer parameters (read -> const); `var<workgroup>` arrays, which
# become __workgroup__ arrays in the kernel; the entry point's builtins,
# which become koi's; `let`/`var` declarations (u32, bool or a struct read
# from a binding); `if`/`for`/`while`; and the builtin functions the sort
# kernels call.

import re

STRUCTS = {
    "TileInfo": "kvg__segsort_tile_info",
    "TileMeta": "kvg__segsort_tile_meta",
}

TYPES = {"u32": "unsigned", "i32": "int", "bool": "kvg_bool", "f32": "float"}

BUILTINS = {
    "local_invocation_index": "koi_local_index",
    "subgroup_invocation_id": "koi_subgroup_invocation_id",
    "workgroup_id": "koi_workgroup_id",
    "num_workgroups": "koi_num_workgroups",
    "global_invocation_id": "koi_global_id",
}


def c_type(wgsl: str) -> str:
    wgsl = wgsl.strip()
    if wgsl in TYPES:
        return TYPES[wgsl]
    if wgsl in STRUCTS:
        return STRUCTS[wgsl]
    m = re.fullmatch(r"atomic<(\w+)>", wgsl)
    if m:
        return "_Atomic " + c_type(m.group(1))
    raise ValueError(f"koi backend: no C type for {wgsl}")


def split_args(text: str) -> list[str]:
    """Top-level comma split of a call's argument text."""
    args, depth, cur = [], 0, ""
    for ch in text:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        if ch == "," and depth == 0:
            args.append(cur.strip())
            cur = ""
        else:
            cur += ch
    if cur.strip():
        args.append(cur.strip())
    return args


def find_call(text: str, start: int) -> int:
    """Index just past the parenthesis closing the one at start."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return i + 1
    raise ValueError(f"koi backend: unbalanced call in {text}")


def rewrite_calls(text: str) -> str:
    """WGSL builtin calls -> C (recursively, innermost first)."""
    out, i = "", 0
    pattern = re.compile(r"\b(\w+)\(")
    while True:
        m = pattern.search(text, i)
        if not m:
            return out + text[i:]
        name = m.group(1)
        open_at = m.end() - 1
        close = find_call(text, open_at)
        args = [rewrite_calls(a) for a in split_args(text[open_at + 1:close - 1])]
        out += text[i:m.start()] + call(name, args)
        i = close


def call(name: str, a: list[str]) -> str:
    if name == "select":
        return f"(({a[2]}) ? ({a[1]}) : ({a[0]}))"
    if name == "extractBits":
        return f"((({a[0]}) >> ({a[1]})) & ((1u << ({a[2]})) - 1u))"
    if name == "subgroupShuffleXor":
        return f"koi_subgroup_shuffle_xor({a[0]}, {a[1]})"
    if name == "subgroupShuffle":
        return f"koi_subgroup_shuffle({a[0]}, {a[1]})"
    if name == "min":
        return f"KVG_MIN({a[0]}, {a[1]})"
    if name == "max":
        return f"KVG_MAX({a[0]}, {a[1]})"
    if name == "u32":
        return f"((unsigned)({a[0]}))"
    if name == "workgroupBarrier":
        return "koi_workgroup_barrier()"
    if name == "storageBarrier":
        return "koi_storage_barrier()"
    if name == "atomicAdd":
        return f"atomic_fetch_add_explicit({a[0]}, {a[1]}, memory_order_relaxed)"
    if name == "atomicSub":
        return f"atomic_fetch_sub_explicit({a[0]}, {a[1]}, memory_order_relaxed)"
    if name == "atomicMax":
        return f"atomic_fetch_max_explicit({a[0]}, {a[1]}, memory_order_relaxed)"
    if name == "atomicLoad":
        return f"atomic_load_explicit({a[0]}, memory_order_relaxed)"
    if name == "atomicStore":
        return f"atomic_store_explicit({a[0]}, {a[1]}, memory_order_relaxed)"
    if name in ("countOneBits",):
        return f"koi_count_one_bits({a[0]})"
    if name in STRUCTS:
        fields = ", ".join(a)
        return f"(({STRUCTS[name]}){{ {fields} }})"
    # control flow and anything already C (for, while, if, sizeof...)
    return f"{name}({', '.join(a)})"


def strip_calls(expr: str) -> str:
    """The expression with every call's arguments removed (for typing)."""
    out, i = "", 0
    pattern = re.compile(r"\b(\w+)\(")
    while True:
        m = pattern.search(expr, i)
        if not m:
            return out + expr[i:]
        close = find_call(expr, m.end() - 1)
        out += expr[i:m.start()] + m.group(1) + "()"
        i = close


def infer_type(expr: str, element_types: dict[str, str]) -> str:
    m = re.fullmatch(r"\s*(\w+)\[.*\]\s*", expr)
    if m and m.group(1) in element_types and element_types[m.group(1)] in STRUCTS.values():
        return element_types[m.group(1)]
    bare = strip_calls(expr).replace("<<", " ").replace(">>", " ")
    # parenthesized comparisons are still comparisons
    if re.search(r"(==|!=|<=|>=|<|>|&&|\|\||!\w)", bare):
        return "kvg_bool"
    if re.fullmatch(r"\s*(true|false)\s*", expr):
        return "kvg_bool"
    return "unsigned"


def translate(wgsl: str, name: str, overrides: dict[str, str] | None = None,
              records: str | None = None, gather: bool = False) -> str:
    """One generated WGSL kernel -> a koi C __compute__ kernel named name
    (overrides: values for its override constants). records: a C record type
    with the key in .xy; the kernel then reads its keys from source (an array
    of them) instead of global_keys. gather: it also writes the sorted records
    (sorted[i] = source[value index]) instead of keys and value indices."""
    lines = wgsl.split("\n")
    consts: dict[str, str] = {}
    params: list[str] = []
    element_types: dict[str, str] = {}
    struct_bindings: set[str] = set()
    workgroup: list[str] = []
    body: list[str] = []
    builtins: dict[str, str] = {}
    workgroup_size = None
    i = 0

    # module scope
    while i < len(lines):
        line = re.sub(r"\s*//.*$", "", lines[i].strip())
        i += 1
        if not line or line.startswith("enable "):
            continue
        m = re.fullmatch(r"(?:override|const) (\w+): u32 = (\w+);", line)
        if m:
            consts[m.group(1)] = (overrides or {}).get(m.group(1), m.group(2))
            continue
        if line.startswith("struct "):
            while not lines[i - 1].strip().endswith("}"):
                i += 1
            continue
        m = re.fullmatch(r"@group\(0\) @binding\(\d+\) var(?:<(\w+)(?:, (\w+))?>)? (\w+): (.+);", line)
        if m:
            space, access, var, ty = m.groups()
            const = "const " if (access or "read") == "read" and space != "uniform" and "atomic" not in ty else ""
            am = re.fullmatch(r"array<(.+)>", ty)
            if am:
                elem = c_type(am.group(1))
                element_types[var] = elem
                params.append(f"{const}{elem} * const {var}")
            else:
                elem = c_type(ty)
                element_types[var] = elem
                struct_bindings.add(var)
                params.append(f"{const}{elem} * const {var}")
            continue
        m = re.fullmatch(r"var<workgroup> (\w+): array<(\w+), (.+)>;", line)
        if m:
            workgroup.append(f"__workgroup__ {c_type(m.group(2))} {m.group(1)}[{m.group(3)}];")
            continue
        m = re.fullmatch(r"@compute @workgroup_size\((.+)\)", line)
        if m:
            workgroup_size = split_args(m.group(1))
            continue
        if line.startswith("fn "):
            # the entry point's builtins, up to its body
            sig = line
            while not sig.rstrip().endswith("{"):
                sig += " " + lines[i].strip()
                i += 1
            for b, var in re.findall(r"@builtin\((\w+)\) (\w+):", sig):
                builtins[var] = BUILTINS[b]
            break
        raise ValueError(f"koi backend: unexpected module line: {line}")

    # the body, up to its closing brace
    depth = 1
    while i < len(lines):
        line = lines[i]
        i += 1
        depth += line.count("{") - line.count("}")
        if depth <= 0:
            break
        stripped = line.strip()
        m = re.fullmatch(r"const (\w+): u32 = (\w+);", stripped)
        if m:
            consts[m.group(1)] = m.group(2)
            continue
        body.append(line)

    # a declaration spanning lines joined into one
    joined: list[str] = []
    for line in body:
        if joined and re.search(r"\b(let|var) \w+[^;]*$", joined[-1].strip()) and not joined[-1].rstrip().endswith(("{", "}")):
            joined[-1] = joined[-1].rstrip() + " " + line.strip()
        else:
            joined.append(line)
    body = joined

    def subst(text: str) -> str:
        for k, v in consts.items():
            text = re.sub(rf"\b{k}\b", v, text)
        for k, v in builtins.items():
            text = re.sub(rf"\b{k}\b", v, text)
        for k in struct_bindings:
            text = re.sub(rf"\b{k}\.", f"{k}[0].", text)
        return text

    def statement(line: str) -> str:
        if line.strip().startswith("//"):
            return line
        line = re.sub(r"\bvar (\w+): array<(\w+), (\w+)>;",
                      lambda m: f"{c_type(m.group(2))} {m.group(1)}[{m.group(3)}];", line)

        def decl(m, const):
            name_, expr = m.group(1), m.group(2)
            return f"{'const ' if const else ''}{infer_type(expr, element_types)} {name_} = {expr};"

        line = re.sub(r"\blet (\w+) = ([^;]*);", lambda m: decl(m, True), line)
        line = re.sub(r"\bvar (\w+): \w+ = ([^;]*);", lambda m: decl(m, False), line)
        line = re.sub(r"\bvar (\w+) = ([^;]*);", lambda m: decl(m, False), line)
        # if conditions get parentheses (WGSL's are optional)
        line = re.sub(r"\bif (?!\()(.+?) \{", r"if (\1) {", line)
        return rewrite_calls(line)

    if records is not None:
        params.append(f"const {records} * const source")
        body = [re.sub(r"= global_keys\[([^\]]*)\];", r"= source[\1].xy;", line) for line in body]
    if gather:
        params.append(f"{records} * const sorted")
        body = [line for line in body if not re.match(r"\s*global_keys\[[^=]*\] = ", line)]
        body = [re.sub(r"global_value_indices\[([^\]]*)\] = ([^;]*);", r"sorted[\1] = source[\2];", line) for line in body]
    # bindings the kernel no longer uses
    text = "\n".join(body)
    params = [p for p in params if re.search(rf"\b{p.split()[-1]}\b", text)]

    out = []
    size = ", ".join(subst(s) for s in workgroup_size)
    out.append(f"__compute__ koi_workgroup_size({size})")
    out.append(f"void {name}(")
    out.append(",\n".join("    " + subst(p) for p in params))
    out.append(")")
    out.append("{")
    for w in workgroup:
        out.append("    " + subst(w))
    for line in body:
        out.append(statement(subst(line)))
    out.append("}")
    return "\n".join(out) + "\n"
