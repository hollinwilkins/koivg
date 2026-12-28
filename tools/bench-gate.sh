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
# What fails a scene is the work, not the time a frame took: frame times mix
# the GPU's work with when the CPU got to submit it (its clock, wake-ups,
# other load), and a change that makes the CPU's part cheaper can leave a
# GPU-bound frame later. So each scene is judged on:
#   gpu       its GPU busy time a frame, from a Metal System Trace with the
#             GPU pinned at its Maximum state (benchmarks/gpu_busy.py):
#             the least over the runs
#   encode, submit, process
#             the instructions retired encoding and in kvg_end_frame (the
#             harness's thread), and by the whole process, a frame: the
#             median over the runs
# and shows, without judging, its frame time, its frames' periods (median
# and p99) and its encode time. Instruction counts need a harness that
# prints them (a BASE from before them is judged on its GPU time alone).
#
# Each round runs every scene with both builds, back to back (which goes
# first alternates), so drift falls on both alike: pipelined, and --hot
# (the thread polling at the highest priority) when the harness has it,
# each run its own process. Then KOIVG_BENCH_GPU_ROUNDS rounds trace the
# scenes' GPU work, a trace a build a round (each scene its own process in
# it; which build first alternates).
#
# A scene fails when HEAD's GPU time is more than the tolerance above
# BASE's (and by more than the floor), or its instructions are more than
# the instruction tolerance above (and by more than that floor), and it
# still is after KOIVG_BENCH_CONFIRM more rounds of it, all runs counted.
#
# Environment:
#   KOIVG_BENCH_ROUNDS     timed rounds, each build once a round (default 3)
#   KOIVG_BENCH_GPU_ROUNDS traced rounds (default 1)
#   KOIVG_BENCH_CONFIRM    more rounds (of both) for a scene that looks
#                          slower (default 3)
#   KOIVG_BENCH_BUDGET_MS  about how long a run is timed (default 250): a
#                          scene's frames are as many as take that long
#                          (BASE's, from a short run first), 50 to 2000;
#                          a traced run's, at most 300
#   KOIVG_BENCH_FRAMES     frames timed a run, the same for every scene
#                          (default: by the budget)
#   KOIVG_BENCH_TOLERANCE  allowed GPU slowdown, a fraction (default 0.05)
#   KOIVG_BENCH_FLOOR_MS   GPU slowdowns smaller than this pass (default 0.02)
#   KOIVG_BENCH_INSTRUCTION_TOLERANCE
#                          allowed growth in instructions, a fraction
#                          (default 0.02)
#   KOIVG_BENCH_INSTRUCTION_FLOOR
#                          growth smaller than this many million
#                          instructions passes (default 0.02)
#   KOIVG_BENCH_SCENES     the scenes, ;-separated harness arguments
#                          (default: run.sh's)
#   KOI_BACKEND            the GPU backend (default metal)
set -u

if [ $# -ne 2 ]; then
    sed -n '2,64p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
fi

repo=$(git rev-parse --show-toplevel) || exit 2
common=$(git rev-parse --path-format=absolute --git-common-dir) || exit 2
base=$(git rev-parse --verify "$1^{commit}") || exit 2
head=$(git rev-parse --verify "$2^{commit}") || exit 2
# (from a hook, git's own variables would point the worktrees' commands at
# this repository)
for v in $(git rev-parse --local-env-vars); do unset "$v"; done

rounds=${KOIVG_BENCH_ROUNDS:-3}
gpu_rounds=${KOIVG_BENCH_GPU_ROUNDS:-1}
confirm=${KOIVG_BENCH_CONFIRM:-3}
budget=${KOIVG_BENCH_BUDGET_MS:-250}
frames=${KOIVG_BENCH_FRAMES:-}
tolerance=${KOIVG_BENCH_TOLERANCE:-0.05}
floor=${KOIVG_BENCH_FLOOR_MS:-0.02}
ins_tolerance=${KOIVG_BENCH_INSTRUCTION_TOLERANCE:-0.02}
ins_floor=${KOIVG_BENCH_INSTRUCTION_FLOOR:-0.02}
# (the benchmarks' scripts beside this one)
tools=$(cd "$(dirname "$0")/.." && pwd)
template=$tools/benchmarks/gpu-maximum.tracetemplate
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

# the harness of the source in dir, built in build. A build is kept for the
# submodule commits it was configured with (in build/.submodules): koicc is
# built when configuring, and a submodule moved is a link to another
# worktree whose files ninja's times can't tell from those built, so other
# commits build afresh
build_harness() {
    dir=$1
    build=$2
    log=$3
    submodules=$(git -C "$dir" ls-tree -r HEAD | awk '$2 == "commit" { print $4, $3 }')
    if [ -f "$build/CMakeCache.txt" ] && [ "$(cat "$build/.submodules" 2>/dev/null)" != "$submodules" ]; then
        say "$(basename "$build"): its submodules moved; building afresh"
        rm -rf "$build"
    fi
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
            -DKOIVG_RAYLIB=OFF $reuse > "$log" 2>&1 || { rm -f "$build/CMakeCache.txt"; return 1; }
        echo "$submodules" > "$build/.submodules"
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
# each scene's frames a run: as many as the budget, from BASE's frame time
# (a short run), unless KOIVG_BENCH_FRAMES sets them
counts=$bench/logs/frames.txt
: > "$counts"
echo "$scenes" | tr ';' '\n' | while read -r name args; do
    [ -n "$name" ] || continue
    n=$frames
    if [ -z "$n" ]; then
        # shellcheck disable=SC2086
        ms=$(cd "$bench/src-base" && "$bench/build-base/examples/glfw3-harness/glfw3-harness" --bench 30 --profile 0 --format rgba8 $args 2>&1 < /dev/null \
            | sed -n 's/.*frame *\([0-9.]*\) ms.*/\1/p')
        n=$(python3 -I -c 'import sys; ms = float(sys.argv[1] or 0); b = float(sys.argv[2]); print(max(50, min(2000, int(b / ms) if ms > 0 else 50)))' "$ms" "$budget")
    fi
    echo "$name $n" >> "$counts"
done
say "frames a run: $(tr '\n' ' ' < "$counts")"
# the scenes named (all when none): each line a scene's name, then its
# harness arguments
scene_lines() {
    only=$1
    echo "$scenes" | tr ';' '\n' | while read -r name args; do
        [ -n "$name" ] || continue
        [ -z "$only" ] || echo " $only " | grep -q " $name " || continue
        echo "$name $args"
    done
}
# scenes with a build, pipelined, each its own process (one run after
# another in a process would carry the first's state into the next's
# numbers): each one's times, periods and instructions (the harness's
# lines, joined)
run_scenes() {
    role=$1
    only=$2
    harness=$bench/build-$role/examples/glfw3-harness/glfw3-harness
    hot=""
    grep -q '"--hot"' "$bench/src-$role/examples/glfw3-harness/main.c" && hot=--hot
    scene_lines "$only" | while read -r name args; do
        n=$(awk -v s="$name" '$1 == s { print $2 }' "$counts")
        # shellcheck disable=SC2086
        out=$(cd "$bench/src-$role" && "$harness" --bench "${n:-50}" $hot --profile 0 --format rgba8 $args 2>&1 < /dev/null \
            | grep -E ' (encode|period|instructions) ' | tr '\n' ' ')
        echo "$role $name pipe $out" >> "$results"
    done
}
# scenes with a build, traced with the GPU pinned, in one trace (each scene
# its own process, told apart by its id): each one's GPU busy time a frame
# (all left out when the GPU's state didn't hold)
run_gpu() {
    role=$1
    only=$2
    harness=$bench/build-$role/examples/glfw3-harness/glfw3-harness
    trace=$bench/traces/$role.trace
    map=$bench/traces/$role.map
    drive=$bench/traces/$role.sh
    mkdir -p "$bench/traces"
    rm -rf "$trace" "$map"
    {
        echo "#!/bin/sh"
        echo "cd '$bench/src-$role' || exit 1"
        scene_lines "$only" | while read -r name args; do
            n=$(awk -v s="$name" '$1 == s { print $2 }' "$counts")
            n=${n:-50}
            [ "$n" -gt 300 ] && n=300
            echo "sh -c 'echo \"\$\$ $name\" >> \"$map\"; exec \"\$0\" \"\$@\"' '$harness' --bench $n --profile 0 --format rgba8 $args > /dev/null 2>&1 < /dev/null"
        done
    } > "$drive"
    chmod +x "$drive"
    xcrun xctrace record --quiet --no-prompt --template "$template" --output "$trace" \
        --env "KOI_BACKEND=$KOI_BACKEND" --launch -- "$drive" > /dev/null 2>&1 < /dev/null
    if python3 -I "$tools/benchmarks/gpu_state.py" "$trace" --expect Maximum > /dev/null 2>&1; then
        python3 -I "$tools/benchmarks/gpu_busy.py" "$trace" --map "$map" 2>&1 | while read -r name rest; do
            echo "$role $name gpu $rest" >> "$results"
        done
    else
        say "$role: the GPU's state didn't hold at Maximum; round left out"
    fi
}
# rounds of the scenes named (all when none): kind run (timed), each scene
# with both builds back to back, or gpu (traced), a trace a build; which
# build goes first alternates
run_rounds() {
    n=$1
    only=$2
    kind=$3
    for r in $(seq 1 "$n"); do
        say "$kind round $r of $n${only:+ ($only)}"
        first=base second=head
        [ $((r % 2)) -eq 0 ] && first=head second=base
        if [ "$kind" = gpu ]; then
            run_gpu "$first" "$only"; run_gpu "$second" "$only"
        else
            scene_lines "$only" | while read -r name _; do
                run_scenes "$first" "$name"; run_scenes "$second" "$name"
            done
        fi
    done
}
# timed rounds, then traced ones (where xctrace and the template are)
rounds_all() {
    run_rounds "$1" "$2" run
    if command -v xcrun > /dev/null && [ -f "$template" ]; then
        run_rounds "$3" "$2" gpu
    else
        say "no xctrace or $template: GPU times not traced"
    fi
}

# the results as a table, then a line SLOWER: and the scenes slower
compare() {
    python3 -I - "$results" "$tolerance" "$floor" "$ins_tolerance" "$ins_floor" "${base:0:10}" "${head:0:10}" <<'EOF'
import re, statistics, sys
path, base, head = sys.argv[1], sys.argv[6], sys.argv[7]
tolerance, floor, ins_tolerance, ins_floor = (float(v) for v in sys.argv[2:6])
# a metric: its pattern, unit, how runs combine, and (tolerance, floor) when judged
metrics = {
    'gpu': (r'gpu busy\s+([\d.]+) ms', 'ms', min, (tolerance, floor)),
    'encode': (r'instructions encode\s+([\d.]+) M', 'M ins', statistics.median, (ins_tolerance, ins_floor)),
    'submit': (r'instructions encode\s+[\d.]+ M\s+submit\s+([\d.]+) M', 'M ins', statistics.median, (ins_tolerance, ins_floor)),
    'process': (r'process\s+([\d.]+) M', 'M ins', statistics.median, (ins_tolerance, ins_floor)),
    'frame': (r'\sframe\s+([\d.]+) ms', 'ms', min, None),
    'period': (r'period\s+([\d.]+) ms', 'ms', statistics.median, None),
    'p99': (r'p99\s+([\d.]+) ms', 'ms', statistics.median, None),
    'encode-ms': (r'^\S+\s+encode\s+([\d.]+) ms', 'ms', statistics.median, None),
}
values, order = {}, []
for line in open(path):
    parts = line.split(None, 3)
    if len(parts) < 4:
        continue
    role, name, kind, rest = parts
    if name not in order:
        order.append(name)
    for metric, (pattern, _, _, _) in metrics.items():
        if (kind == 'gpu') != (metric == 'gpu'):
            continue
        m = re.search(pattern, rest)
        if m:
            values.setdefault((role, name, metric), []).append(float(m.group(1)))
slower = []
print(f"{'scene':18s} {'metric':10s} {'base ' + base:>18s} {'head ' + head:>18s} {'change':>8s} {'runs':>5s}")
for name in order:
    for metric, (_, unit, combine, judge) in metrics.items():
        b, h = values.get(('base', name, metric)), values.get(('head', name, metric))
        if h is None:
            continue
        if b is None:
            print(f"{name:18s} {metric:10s} {'(none)':>18s} {combine(h):12.4f} {unit:5s}")
            continue
        bv, hv = combine(b), combine(h)
        change = (hv - bv) / bv if bv > 0 else 0.0
        bad = judge is not None and hv - bv > judge[1] and change > judge[0]
        mark = '  SLOWER' if bad else ('' if judge is not None else '  (shown)')
        print(f"{name:18s} {metric:10s} {bv:12.4f} {unit:5s} {hv:12.4f} {unit:5s} {change:+7.1%} {len(h):5d}{mark}")
        if bad and name not in slower:
            slower.append(name)
    if ('head', name, 'gpu') not in values and ('head', name, 'encode') not in values:
        print(f"{name:18s} (nothing judged was measured)")
        if name not in slower:
            slower.append(name)
print('SLOWER: ' + ' '.join(slower))
EOF
}

rounds_all "$rounds" "" "$gpu_rounds"
report=$(compare)
slower=$(echo "$report" | sed -n 's/^SLOWER: *//p')
if [ -n "$slower" ] && [ "$confirm" -gt 0 ]; then
    echo "$report" | grep -v '^SLOWER:' >&2
    say "slower: $slower; confirming with $confirm more rounds"
    rounds_all "$confirm" "$slower" "$confirm"
    report=$(compare)
    slower=$(echo "$report" | sed -n 's/^SLOWER: *//p')
fi
echo "$report" | grep -v '^SLOWER:'
if [ -n "$slower" ]; then
    echo ""
    echo "bench-gate: more GPU time than $tolerance (and $floor ms) or more instructions than $ins_tolerance (and $ins_floor M), confirmed: $slower"
    echo "bench-gate: KOIVG_SKIP_BENCH=1 skips the gate (for a known, accepted cost)"
    exit 1
fi
echo ""
echo "bench-gate: no regressions"
