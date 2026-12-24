#!/bin/bash
# Benchmark regression gate: builds two commits' glfw3 harness and times
# benchmarks/run.sh's scenes with each, alternating, and fails when HEAD is
# slower than BASE on any of them.
#
#   tools/bench-gate.sh BASE HEAD
#
# The reference-transaction hook (tools/hooks/reference-transaction) runs it
# whenever main is about to move; run it by hand to check a branch first:
#   tools/bench-gate.sh main my-branch
#
# Each commit is built in a detached worktree under .git/koivg-bench (its
# submodules at the commits it records: the checkout's own when they match
# and are clean, else a worktree of that submodule), in a Release build kept
# there, so later runs only rebuild what changed. Only the harness is built.
#
# A scene fails when HEAD's best (least) frame or encode time over the
# rounds is more than the tolerance above BASE's, and by more than the floor.
#
# Environment:
#   KOIVG_BENCH_ROUNDS     rounds, each build once a round (default 2)
#   KOIVG_BENCH_FRAMES     frames timed a run (default 300)
#   KOIVG_BENCH_TOLERANCE  allowed slowdown, a fraction (default 0.05)
#   KOIVG_BENCH_FLOOR_MS   slowdowns smaller than this pass (default 0.02)
#   KOIVG_BENCH_SCENES     the scenes, ;-separated harness arguments
#                          (default: run.sh's)
#   KOI_BACKEND            the GPU backend (default metal)
set -u

if [ $# -ne 2 ]; then
    sed -n '2,29p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
fi

repo=$(git rev-parse --show-toplevel) || exit 2
common=$(git rev-parse --path-format=absolute --git-common-dir) || exit 2
base=$(git rev-parse --verify "$1^{commit}") || exit 2
head=$(git rev-parse --verify "$2^{commit}") || exit 2
# (from a hook, git's own variables would point the worktrees' commands at
# this repository)
for v in $(git rev-parse --local-env-vars); do unset "$v"; done

rounds=${KOIVG_BENCH_ROUNDS:-2}
frames=${KOIVG_BENCH_FRAMES:-300}
tolerance=${KOIVG_BENCH_TOLERANCE:-0.05}
floor=${KOIVG_BENCH_FLOOR_MS:-0.02}
export KOI_BACKEND=${KOI_BACKEND:-metal}
# run.sh's scenes: a name, then the harness's arguments
scenes=${KOIVG_BENCH_SCENES:-"tiger tiger;tigers tigers;paris30k paris;fast-path fast-path;fast-path-coarse --coarse fast-path;fast-path-paths fast-path-paths;fast-path-large --size 2048 fast-path-large"}

bench=$common/koivg-bench
mkdir -p "$bench/logs" "$bench/subs"
say() { echo "bench-gate: $*" >&2; }

# a commit's source in worktree dir: checked out, its submodules linked in
prepare_source() {
    sha=$1
    dir=$2
    if [ ! -e "$dir/.git" ]; then
        git -C "$repo" worktree add --quiet --detach "$dir" "$sha" || return 1
    else
        git -C "$dir" checkout --quiet --detach --force "$sha" 2>/dev/null || return 1
    fi
    git -C "$repo" config --file .gitmodules --get-regexp '\.path$' | while read -r _ path; do
        want=$(git -C "$repo" ls-tree "$sha" -- "$path" | awk '{print $3}')
        [ -n "$want" ] || continue
        sub=$repo/$path
        if [ "$(git -C "$sub" rev-parse HEAD 2>/dev/null)" = "$want" ] && [ -z "$(git -C "$sub" status --porcelain 2>/dev/null)" ]; then
            target=$sub
        else
            target=$bench/subs/$(basename "$path")-$want
            if [ ! -e "$target/.git" ]; then
                say "$path at ${want:0:10}: a worktree of it"
                git -C "$sub" worktree add --quiet --detach "$target" "$want" || return 1
            fi
        fi
        # (the checkout left an empty directory, or an old link)
        if [ -L "$dir/$path" ] || { [ -d "$dir/$path" ] && [ -z "$(ls -A "$dir/$path")" ]; }; then
            rm -rf "$dir/$path"
        fi
        [ -e "$dir/$path" ] || ln -s "$target" "$dir/$path"
    done || return 1
}

# the harness of the source in dir, built in build
build_harness() {
    dir=$1
    build=$2
    log=$3
    if [ ! -f "$build/CMakeCache.txt" ]; then
        # (dependencies fetched already, by the checkout's own builds, reused)
        reuse=""
        for name in libpng wgpu_native; do
            for b in build-release build-debug; do
                src=$repo/$b/_deps/$name-src
                if [ -d "$src" ]; then
                    upper=$(echo "$name" | tr '[:lower:]' '[:upper:]')
                    reuse="$reuse -DFETCHCONTENT_SOURCE_DIR_$upper=$src"
                    break
                fi
            done
        done
        # shellcheck disable=SC2086
        cmake -S "$dir" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DKOIVG_INCLUDE_TESTS=OFF \
            -DKOIVG_RAYLIB=OFF $reuse > "$log" 2>&1 || return 1
    fi
    cmake --build "$build" --target glfw3-harness >> "$log" 2>&1
}

for role in base head; do
    sha=$base
    [ "$role" = head ] && sha=$head
    say "building $role (${sha:0:10})"
    if ! prepare_source "$sha" "$bench/src-$role"; then
        say "couldn't check out $role ($sha)"
        exit 1
    fi
    if ! build_harness "$bench/src-$role" "$bench/build-$role" "$bench/logs/build-$role.txt"; then
        say "$role didn't build: see $bench/logs/build-$role.txt"
        exit 1
    fi
done

results=$bench/logs/results.txt
: > "$results"
run_build() {
    role=$1
    harness=$bench/build-$role/examples/glfw3-harness/glfw3-harness
    echo "$scenes" | tr ';' '\n' | while read -r name args; do
        [ -n "$name" ] || continue
        # shellcheck disable=SC2086
        line=$(cd "$bench/src-$role" && "$harness" --bench "$frames" --profile 0 --format rgba8 $args 2>&1 | grep ' encode ')
        echo "$role $name $line" >> "$results"
    done
}
for r in $(seq 1 "$rounds"); do
    say "round $r of $rounds"
    if [ $((r % 2)) -eq 1 ]; then run_build base; run_build head; else run_build head; run_build base; fi
done

python3 -I - "$results" "$tolerance" "$floor" "${base:0:10}" "${head:0:10}" <<'EOF'
import re, sys
path, tolerance, floor, base, head = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4], sys.argv[5]
best = {}
order = []
for line in open(path):
    parts = line.split(None, 2)
    if len(parts) < 3:
        continue
    role, name, rest = parts
    m = re.search(r'encode\s+([\d.]+) ms.*?frame\s+([\d.]+) ms', rest)
    if not m:
        continue
    if name not in order:
        order.append(name)
    for metric, value in (('encode', float(m.group(1))), ('frame', float(m.group(2)))):
        key = (role, name, metric)
        best[key] = min(best.get(key, value), value)
failed = []
print(f"{'scene':18s} {'metric':7s} {'base ' + base:>17s} {'head ' + head:>17s} {'change':>8s}")
for name in order:
    for metric in ('frame', 'encode'):
        b, h = best.get(('base', name, metric)), best.get(('head', name, metric))
        if b is None or h is None:
            print(f"{name:18s} {metric:7s} {'(missing)':>17s}")
            continue
        change = (h - b) / b if b > 0 else 0.0
        bad = h - b > floor and change > tolerance
        print(f"{name:18s} {metric:7s} {b:14.3f} ms {h:14.3f} ms {change:+7.1%}{'  REGRESSION' if bad else ''}")
        if bad:
            failed.append(f"{name} {metric}")
if failed:
    print(f"\nbench-gate: slower than {tolerance:.0%} (and {floor} ms): {', '.join(failed)}")
    print("bench-gate: KOIVG_SKIP_BENCH=1 skips the gate (for a known, accepted cost)")
    sys.exit(1)
print("\nbench-gate: no regressions")
EOF
