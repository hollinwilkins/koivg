# koivg benchmarks

`run.sh` times koivg's benchmark scenes with the glfw3 harness: headless,
a 1024×1024 rgba8 target (2048×2048 for fast-path-large), and 30 frames to warm up before the timed ones.
It reports:

- **encode:** `kvg_begin_frame` to the scene drawn, the median.
- **submit:** `kvg_end_frame`, the median.
- **frame:** the timed frames' wall time divided by their number. Two frames
  are in flight, and nothing waits for a frame's GPU work except the frame
  two later.
- **period:** each frame's start to the next's: the median, p90, p99 and
  max. Stalls show in the tail without moving the median.
- **instructions** (macOS): those retired by the benchmarking thread
  encoding and in `kvg_end_frame` (medians), and by the whole process a
  frame, the driver's threads too. Instructions don't depend on the CPU's
  clock or on when the thread ran, so they vary far less than times:
  well under 1% from run to run. Cycles are shown too.

It then GPU-profiles 20 frames and lists each kernel's and render pass's time
per frame. While warming up, frames use the next-frame overflow policy, so
the buffers grow to fit. The timed frames use `kvg_overflow_policy_none`,
which reads nothing back.

```sh
cmake --build <build> --target glfw3-harness
KOI_BACKEND=metal benchmarks/run.sh <build>                 # all of them
KOI_BACKEND=metal benchmarks/run.sh <build> fast-path       # one
KOI_BACKEND=metal SYNC=1 PIN=Maximum benchmarks/run.sh <build>   # latency, GPU pinned
KOI_BACKEND=metal HOT=1 PIN=Maximum benchmarks/run.sh <build>    # steadiest: GPU busy time too
```

`FRAMES` and `PROFILE_FRAMES` set how many frames are timed and profiled.

## Steady numbers

A frame's time mixes the GPU's work with when the CPU got to submit it.
On a GPU-bound scene, a change that makes the CPU's work cheaper can make
frames *later*: the thread sleeps longer between frames, wakes later or at
a lower clock, and the GPU waits for it now and then. (Scenes recorded once
and appended, 2026-12-27: sixteen tigers' encoding went from 0.19 to 0.03 ms
and their frame from 1.05 to 1.16 ms, the GPU's work the same; spinning
0.25 ms a frame made the two builds equal.) So:

- **GPU work: `PIN=Maximum`.** `benchmarks/gpu_busy.py` reads the trace's
  GPU busy time a frame (each command buffer's work, merged; their
  median). It doesn't depend on the clock or on when frames were submitted.
- **CPU work: instructions.** Compare the instruction counts, not the
  encode and submit times.
- **Times: `HOT=1`** (the harness's `--hot`): the benchmarking thread at
  the highest priority, polling for frames instead of sleeping, as a game
  loop does. The tail is shorter and the frame time steadier.
- **Stalls: the period's p99 and max.** The frame time (wall time / frames)
  moves with them; the median period doesn't.

## The GPU's clock

Apple GPUs choose their clock themselves, from the work they see. The policy
is Apple's firmware's and isn't documented, and no API can ask for a clock.

A frame that is waited for before the next leaves the GPU idle between
frames. koivg submits one command buffer per frame, and with that pattern the
GPU stays at its lowest clock. The result is up to 5× slower, and it changes
from run to run.

So there are two ways to get numbers worth comparing:

- **Throughput, the default:** frames are pipelined as an app runs them, and
  the GPU stays busy.
- **Latency:** `SYNC=1` waits for each frame. Use it with `PIN=STATE`, which
  holds the GPU at a fixed performance state with Apple's tools. Each run is
  recorded with Instruments (`xctrace`) using a template that induces that
  state. `benchmarks/gpu_state.py` then checks the trace's GPU performance
  state track and fails the run unless the state held for 99% of it (it takes
  a moment to apply). The traces
  are kept in `<build>/benchmark-traces`, and Instruments opens them.

### Pinning the GPU: the template

`benchmarks/gpu-maximum.tracetemplate` is a Metal System Trace template
made in Instruments, because `xctrace` has no option for the state. To make
it again, or to make another state's template:

1. Open Instruments (in Xcode, *Xcode → Open Developer Tool → Instruments*)
   and choose the **Metal System Trace** template.
2. In the **Metal Application** instrument's settings, set the GPU
   performance state to **Maximum**. Keep **GPU**, which records the
   performance state track the check reads. Remove **Metal Resource Events**
   and the display instruments.
3. Save it as a template (*File → Save as Template…*) to
   `benchmarks/gpu-maximum.tracetemplate`. Save `gpu-medium.tracetemplate`
   or `gpu-minimum.tracetemplate` for `PIN=Medium` or `PIN=Minimum`.

Recording has a cost that can't be turned off, because the state is set by
the tracing instrument. It adds CPU time to every Metal call: about 0.1–0.2 ms
to koivg's `kvg_end_frame`, and 0.25–0.3 ms to a synchronized frame of
Vello's. GPU-bound frames barely change. Compare pinned numbers only with
pinned numbers.

### Captures for Xcode

To see where a frame's GPU time goes kernel by kernel, or line by line in a
shader, capture a frame and open it in Xcode's Metal debugger:

```sh
MTL_CAPTURE_ENABLED=1 KOI_DEBUG_LABELS=1 KOI_BACKEND=metal \
  <build>/examples/glfw3-harness/glfw3-harness --bench 20 --format rgba8 \
  --capture /tmp/tiger.gputrace tiger
open /tmp/tiger.gputrace
```

`KOI_DEBUG_LABELS=1` names each launch and draw after its kernel or shaders.

## The benchmarks

| Benchmark | Harness scene | What it draws |
|---|---|---|
| `tiger` | `tiger` | The Ghostscript tiger (`tests/assets/svg`), filling the target. |
| `tigers` | `tigers` | Sixteen tigers, turning: the tiger recorded once as a `kvg_scene` and appended 16 times. |
| `paris30k` | `paris` | Paris 30k: about 30k paths, many of them abutting. |
| `fast-path` | `fast-path`, then the same with `--coarse`, and `fast-path-paths` | A UI: 30 panels with about 3,700 rects, 60 rect clips (nested scroll views, scrolling) and 60 blurred shadows. |
| `fast-path-large` | `fast-path-large`, at `--size 2048` | `fast-path`'s UI filling a 2048×2048 target: 120 panels whose headers and rows are text (Open Sans), about 7,200 text runs. |

The three `fast-path` runs quantify koivg's fast path for rects, rect clips
and blurs:

- **`fast-path`** draws with `kvg_draw_rect`, `kvg_clip_rect` and
  `kvg_draw_blur`. These use analytic coverage, with no strips and no coarse
  ranges.
- **`--coarse`** draws the same scene with every draw rendered by coarse
  rendering.
- **`fast-path-paths`** draws the rects and clips as paths and path clips
  (the blurs stay blurs), so they go through flattening, tiles and strips.

The two variants render the same image: the regression test holds a golden
for each, and they match within rounding.

## Results

Apple M2 Max, Metal, pipelined (2 frames in flight), 400 frames, 2026-12-21.

| Benchmark | Encode | Submit | Frame |
|---|---:|---:|---:|
| tiger | 0.06 ms | 0.21 ms | 0.74 ms |
| tigers | 0.22 ms | 0.28 ms | 1.06 ms |
| fast-path | 0.15 ms | 0.26 ms | 0.48 ms |

## The regression gate

`tools/bench-gate.sh BASE HEAD` builds both commits' harness and runs the
benchmarks with each. It judges a scene on its work, as above, not on its
frame time:

- **GPU:** its GPU busy time a frame, traced with the GPU pinned at
  Maximum (1 round), the least of the runs. It fails more than 5% (and
  0.02 ms) above BASE's.
- **CPU:** the instructions encoding, in `kvg_end_frame` and in the whole
  process a frame (3 timed rounds, `--hot`), the medians. Each fails more
  than 2% (and 0.02 M instructions) above BASE's. A BASE whose harness
  doesn't count them is judged on its GPU time alone.
- **Shown, not judged:** the frame time, the period's median and p99, and
  the encode time.

A scene that fails runs 3 more rounds of both, and fails only if it still
does with every run counted.

- **Interleaved.** Each round runs a scene with both builds back to back
  (a traced round, one build's trace then the other's), and which goes
  first alternates, so heat and other load fall on both.
- **A trace a build a round.** A traced round is one Metal System Trace a
  build, each scene its own process in it (`gpu_busy.py --map` splits it
  by process id): launching xctrace, not the frames, was most of a trace's
  time. Each scene stays its own process, timed or traced: run after
  another in one process, a scene's numbers carry the first's state
  (fast-path-paths after fast-path: 4% more instructions submitting).
- **A time budget.** Each run is timed for about a quarter second: a scene
  gets as many frames as that takes (50 to 2000), from a short run of BASE
  first. The instruction counts it judges vary little from frame to frame.
- **Confirmed.** One noisy round doesn't fail the gate: a scene that looks
  slower runs again, and fails only if it's still slower with every run
  counted.

```sh
tools/bench-gate.sh main my-branch                       # before merging
KOIVG_BENCH_ROUNDS=8 tools/bench-gate.sh main HEAD         # more rounds
```

`tools/install-hooks.sh` installs a `reference-transaction` hook that runs
the gate whenever `main` is about to move: a fast-forward, a merge, a commit
on it, a reset. Regressions refuse the move. It only runs when something the
benchmarks build changed (`koivg.h`, `kui.h`, the dependencies, the harness,
`benchmarks/`, CMake), and only on macOS. `KOIVG_SKIP_BENCH=1` skips it for
a known, accepted cost.

- **Worktrees.** Each commit is built in a detached worktree under
  `.git/koivg-bench`, with its submodules at the commits it records. Release
  builds stay there, so later runs only rebuild what changed. The first run
  also builds koicc, which takes a few minutes, and so does a run whose
  commit moves a submodule: that build starts afresh.
- **Tuning.** `KOIVG_BENCH_ROUNDS`, `KOIVG_BENCH_GPU_ROUNDS`,
  `KOIVG_BENCH_CONFIRM`, `KOIVG_BENCH_BUDGET_MS`, `KOIVG_BENCH_FRAMES`,
  `KOIVG_BENCH_TOLERANCE`, `KOIVG_BENCH_FLOOR_MS`,
  `KOIVG_BENCH_INSTRUCTION_TOLERANCE` and `KOIVG_BENCH_INSTRUCTION_FLOOR`
  tune it, and `KOIVG_BENCH_SCENES` picks the scenes (the script's comment
  lists them).
- **Traces.** The last traced rounds are in `.git/koivg-bench/traces` (a
  build's trace, its scenes' process ids in its `.map`), and open in
  Instruments.
- **Results.** The last run's numbers are in
  `.git/koivg-bench/logs/results.txt`.
