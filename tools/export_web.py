# koivg on an engine's web player, as C sources the engine's own emcc
# compiles (Unity's WebGL plugins, say: its Emscripten, not koicc's): one
# flat directory, each file found by its name.
#
#   python3 tools/export_web.py --koicc PATH --emcc PATH --out DIR
#
# Into DIR:
#   koivg_web_config.h    what the build leaves out (WebGPU, GLES 2, kuijs's
#                         ffi): included first by every file below
#   koivg_web_kernels.c   koicc --koi-emit's: koivg's kernels and shaders for
#                         WebGL 2 (gles30?: what it can't run left out; the CPU
#                         backend's too, its kernels' stubs all there), its
#                         layouts emcc's (KOI_HOSTCC)
#   koivg_web_link.c      koicc --koi-emit's link file
#   koivg_web_runtime.c   Koi's runtime (koi.h's, KOI_IMPLEMENTATION)
#   koivg_web_impl.c      koivg, hw's libraries, layz, kui, kuijs (kuilayout
#                         with it) and kui_engine.h (KUE_EXPORT kept: the engine binds them)
#   koivg_web_qjs_*.c     quickjs-ng's sources (_GNU_SOURCE)
#   *.h                   their headers, with <koi.h> as "koi.h"
#
# emcc: the engine's (a wrapper setting its EM_CONFIG, if it needs one); the
# generated files match its wasm32 layouts, and are generated again for
# another koicc (their Koi ABI checked as they compile).

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KOICC_DIR = ROOT / "dependencies" / "koicc"
HW = ROOT / "dependencies" / "hw"
QJS = ROOT / "dependencies" / "quickjs-ng"

CONFIG = """\
/* koivg on the web, as exported (tools/export_web.py): WebGL 2 alone */
#ifndef KOIVG_WEB_CONFIG_H
#define KOIVG_WEB_CONFIG_H
#define KOI_NO_WEBGPU 1
#define KOI_NO_GLES20 1
#define KUIJS_NO_FFI 1
#endif
"""

KERNEL_SOURCE = """\
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#define KOIVG_IMPLEMENTATION
#include "koivg.h"
"""

IMPL = """\
/* koivg, hw's libraries, layz, kui, kuijs and kui_engine.h (tools/export_web.py) */
#include "koivg_web_config.h"
#define KOIVG_IMPLEMENTATION
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#define HWOTF_WRITER
#define LAYZ_IMPLEMENTATION
#define ANIMZ_IMPLEMENTATION
#define KUI_IMPLEMENTATION
#define KUIJS_IMPLEMENTATION
#define KUI_ENGINE_IMPLEMENTATION
#ifndef KUE_EXPORT
#   define KUE_EXPORT __attribute__((used))
#endif
#include "koivg.h"
#include "layz.h"
#include "kui.h"
#include "kuijs.h"
#include "kui_engine.h"
"""

RUNTIME = """\
/* Koi's runtime (tools/export_web.py) */
#include "koivg_web_config.h"
#define KOI_HOOKS
#define KOI_IMPLEMENTATION
#include "koi.h"
"""

QJS_SOURCES = ["quickjs", "dtoa", "libregexp", "libunicode"]


def quoted(text):
    # (koi.h by name: the directory's own)
    return re.sub(r"#include\s*<koi\.h>", '#include "koi.h"', text)


def copy_header(src, out):
    (out / src.name).write_text(quoted(src.read_text(encoding="utf-8")), encoding="utf-8")


def main():
    p = argparse.ArgumentParser(description="koivg as C sources for an engine's web player")
    p.add_argument("--koicc", required=True, help="a built koicc (koivg's KoiccBuild.cmake's)")
    p.add_argument("--emcc", required=True, help="the engine's emcc (its layouts the generated code's)")
    p.add_argument("--out", required=True, help="the directory (emptied of what it made before)")
    a = p.parse_args()
    # (run from a directory of their own: absolute)
    a.koicc, a.emcc = str(Path(a.koicc).resolve()), str(Path(a.emcc).resolve())
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    for f in out.iterdir():
        if f.is_file() and (f.suffix in (".h", ".c") or f.name.endswith(".c.inc")):
            f.unlink()

    # headers: koivg's, the engine integration's, hw's (its koivg.h a copy
    # of the root's), kb's, quickjs-ng's; koi.h koicc's (the generator's)
    for d in (HW, HW / "dependencies" / "kb", QJS, ROOT / "integrations" / "engine", ROOT):
        for h in sorted(d.glob("*.h")):
            if d == HW and h.name in ("koivg.h", "koi.h"):
                continue
            if h.name == "quickjs-libc.h":
                continue
            copy_header(h, out)
    copy_header(KOICC_DIR / "koi.h", out)
    (out / "koivg_web_config.h").write_text(CONFIG)

    # the kernels, for WebGL 2 (and the CPU's stubs), by the engine's emcc
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        inc = t / "include"
        inc.mkdir()
        shutil.copy(KOICC_DIR / "koi.h", inc / "koi.h")
        (t / "koivg.c").write_text(KERNEL_SOURCE)
        env = dict(os.environ, KOI_HOSTCC=a.emcc)
        cmd = [a.koicc, "-O2", "--koi-backends=gles30?,cpu", f"-I{inc}", f"-I{ROOT}", f"-I{HW}",
               f"-I{HW / 'dependencies' / 'kb'}", f"-I{KOICC_DIR}", "--koi-emit=.", "koivg.c"]
        r = subprocess.run(cmd, cwd=t, env=env)
        if r.returncode != 0:
            sys.exit(f"export_web: koicc failed ({r.returncode})")
        for src, dst in (("koivg.koi.c", "koivg_web_kernels.c"), ("koi-link.c", "koivg_web_link.c")):
            text = quoted((t / src).read_text(encoding="utf-8"))
            (out / dst).write_text('#include "koivg_web_config.h"\n' + text, encoding="utf-8")

    (out / "koivg_web_runtime.c").write_text(RUNTIME)
    (out / "koivg_web_impl.c").write_text(IMPL)
    # quickjs-ng's sources as .inc (an engine compiles every .c it's given),
    # each built through a file of its own
    for q in QJS_SOURCES:
        shutil.copy(QJS / f"{q}.c", out / f"{q}.c.inc")
        (out / f"koivg_web_qjs_{q}.c").write_text(
            f'/* quickjs-ng\'s {q}.c (tools/export_web.py) */\n#define _GNU_SOURCE\n#include "{q}.c.inc"\n')
    print(f"export_web: {out}")


if __name__ == "__main__":
    main()
