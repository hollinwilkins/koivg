# koivg as C sources an engine's own toolchain compiles, for a platform
# koicc doesn't build for itself: an engine's web player (Unity's WebGL
# plugins: its Emscripten, not koicc's), iOS (Xcode's clang), Android (the
# engine's NDK's clang). One flat
# directory, each file found by its name.
#
#   python3 tools/export_sources.py --target web|ios|android --koicc PATH --cc PATH [--cxx PATH] --out DIR
#
# Into DIR (koivg_<target>_*):
#   _config.h      the target's backends and what the build leaves out
#                  (kuijs's ffi among it): included first by every file below
#   _kernels.c     koicc --koi-emit's: koivg's kernels and shaders for the
#                  target's backends (web: WebGL 2, gles30?, what it can't run
#                  left out; ios: Metal, its shaders compiled as a context is
#                  made; android: Vulkan and OpenGL ES 3; the CPU backend's
#                  too, its kernels' stubs all there),
#                  their layouts the compiler's (KOI_HOSTCC)
#   _link.c        koicc --koi-emit's link file
#   _runtime.c/.m  Koi's runtime (koi.h's, KOI_IMPLEMENTATION; Objective-C
#                  where Metal is, without ARC: it counts its own)
#   _impl.c        koivg, hw's libraries, layz, kui, kuijs (kuilayout with
#                  it) and kui_engine.h (KUE_EXPORT kept: the engine binds them)
#   _qjs_*.c       quickjs-ng's sources (_GNU_SOURCE)
#   *.h            their headers, with <koi.h> as "koi.h"
#   vulkan/, vk_video/  android: Vulkan's headers (koicc's pinned ones: the
#                  NDK's are older), found ahead of the NDK's by -I DIR
#
# cc: the engine's compiler for the target (a wrapper setting its EM_CONFIG,
# or naming its SDK and target, if it needs one); the generated files match
# its layouts, and are generated again for another koicc (their Koi ABI
# checked as they compile).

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

# each target's backends, the defines its files are built with, and its
# runtime's language
TARGETS = {
    "web": {
        "what": "on the web: WebGL 2 alone",
        "backends": "gles30?,cpu",
        "defines": ["KOI_NO_WEBGPU", "KOI_NO_GLES20", "KUIJS_NO_FFI", "KUIJS_CLOSURES"],
        "runtime": ".c",
    },
    "android": {
        "what": "on Android: Vulkan, and OpenGL ES 3 where there's no Vulkan",
        "backends": "vulkan,gles30?,cpu",
        "defines": ["KOI_NO_WEBGPU", "KOI_NO_GLES20", "KUIJS_NO_FFI", "KUIJS_CLOSURES", "KVG_CPU_POOL"],
        "runtime": ".c",
        # (the NDK's Vulkan headers older than Koi's: koicc's pinned ones,
        # copied in ahead of them)
        "vulkan_headers": True,
    },
    "ios": {
        "what": "on iOS: Metal alone",
        "backends": "metal,cpu",
        "defines": ["KOI_NO_WEBGPU", "KOI_NO_VULKAN", "KOI_NO_GLES20", "KOI_NO_GLES30", "KUIJS_NO_FFI", "KUIJS_CLOSURES", "KVG_CPU_POOL"],
        "runtime": ".m",
    },
}


def vulkan_headers(given):
    # koicc's pinned Vulkan headers (its tools/fetch-deps.sh vulkan's), or
    # those given
    if given:
        return Path(given)
    m = re.search(r'vulkan-headers-([0-9.]+)', (KOICC_DIR / "CMakeLists.txt").read_text())
    deps = Path(os.environ.get("KOI_DEPS_DIR", Path.home() / ".cache" / "koi-deps"))
    return deps / f"vulkan-headers-{m.group(1)}" / "include"


def config(target, t):
    guard = f"KOIVG_{target.upper()}_CONFIG_H"
    lines = [f"/* koivg {t['what']}, as exported (tools/export_sources.py) */", f"#ifndef {guard}", f"#define {guard}"]
    lines += [f"#define {d} 1" for d in t["defines"]]
    return "\n".join(lines + ["#endif", ""])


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
/* koivg, hw's libraries, layz, kui, kuijs and kui_engine.h (tools/export_sources.py) */
#include "{config}"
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
/* Koi's runtime (tools/export_sources.py) */
#include "{config}"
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
    p = argparse.ArgumentParser(description="koivg as C sources for an engine's toolchain")
    p.add_argument("--target", required=True, choices=sorted(TARGETS))
    p.add_argument("--koicc", required=True, help="a built koicc (koivg's KoiccBuild.cmake's)")
    p.add_argument("--cc", "--emcc", dest="cc", required=True,
                   help="the engine's compiler for the target (its layouts the generated code's)")
    p.add_argument("--cxx", help="its C++ compiler, where koicc can't tell it from --cc (a wrapper's)")
    p.add_argument("--vulkan-headers", help="Vulkan's headers' include directory (default: koicc's, from its deps)")
    p.add_argument("--out", required=True, help="the directory (emptied of what it made before)")
    a = p.parse_args()
    t = TARGETS[a.target]
    pre = f"koivg_{a.target}_"
    conf = pre + "config.h"
    # (run from a directory of their own: absolute)
    a.koicc, a.cc = str(Path(a.koicc).resolve()), str(Path(a.cc).resolve())
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    for f in out.iterdir():
        if f.is_file() and (f.suffix in (".h", ".c", ".m") or f.name.endswith(".c.inc")):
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
    (out / conf).write_text(config(a.target, t))
    if t.get("vulkan_headers"):
        vk = vulkan_headers(a.vulkan_headers)
        if not (vk / "vulkan" / "vulkan_core.h").exists():
            sys.exit(f"export_sources: no Vulkan headers at {vk} (koicc's tools/fetch-deps.sh vulkan, or --vulkan-headers)")
        for d in ("vulkan", "vk_video"):
            shutil.rmtree(out / d, ignore_errors=True)
            if (vk / d).is_dir():
                shutil.copytree(vk / d, out / d)

    # the kernels, for the target's backends (and the CPU's stubs), by the
    # engine's compiler
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        inc = tmp / "include"
        inc.mkdir()
        shutil.copy(KOICC_DIR / "koi.h", inc / "koi.h")
        (tmp / "koivg.c").write_text(f'#include "{conf}"\n' + KERNEL_SOURCE)
        shutil.copy(out / conf, tmp / conf)
        env = dict(os.environ, KOI_HOSTCC=a.cc)
        if a.cxx:
            env["KOI_HOSTCXX"] = str(Path(a.cxx).resolve())
        if t.get("vulkan_headers"):
            # (koicc's own stubs too, which see none of our -I)
            env["CPATH"] = str(out.resolve()) + (os.pathsep + env["CPATH"] if env.get("CPATH") else "")
        cmd = [a.koicc, "-O2", f"--koi-backends={t['backends']}", f"-I{inc}", f"-I{out}", f"-I{ROOT}", f"-I{HW}",
               f"-I{HW / 'dependencies' / 'kb'}", f"-I{KOICC_DIR}", "--koi-emit=.", "koivg.c"]
        r = subprocess.run(cmd, cwd=tmp, env=env)
        if r.returncode != 0:
            sys.exit(f"export_sources: koicc failed ({r.returncode})")
        for src, dst in (("koivg.koi.c", pre + "kernels.c"), ("koi-link.c", pre + "link.c")):
            text = quoted((tmp / src).read_text(encoding="utf-8"))
            (out / dst).write_text(f'#include "{conf}"\n' + text, encoding="utf-8")

    (out / (pre + "runtime" + t["runtime"])).write_text(RUNTIME.format(config=conf))
    (out / (pre + "impl.c")).write_text(IMPL.format(config=conf))
    # quickjs-ng's sources as .inc (an engine compiles every .c it's given),
    # each built through a file of its own
    # (quickjs.c with kuijs's look into closures: tools/kuijs/quickjs_kuijs.c)
    closures = (ROOT / "tools" / "kuijs" / "quickjs_kuijs.c").read_text().replace('#include "quickjs.c"\n', "")
    for q in QJS_SOURCES:
        shutil.copy(QJS / f"{q}.c", out / f"{q}.c.inc")
        (out / f"{pre}qjs_{q}.c").write_text(
            f'/* quickjs-ng\'s {q}.c (tools/export_sources.py) */\n#define _GNU_SOURCE\n#include "{q}.c.inc"\n' +
            (closures if q == "quickjs" else ""))
    print(f"export_sources: {out} ({a.target})")


if __name__ == "__main__":
    main()
