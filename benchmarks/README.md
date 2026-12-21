# koivg benchmarks

`run.sh` times koivg's benchmark scenes with the glfw3 harness: headless,
a 1024×1024 rgba8 target, 30 frames to warm up, then the median of 200
frames. It reports:

- **encode:** `kvg_begin_frame` to the scene drawn;
- **submit+gpu:** `kvg_end_frame` and `koi_device_synchronize`;
- **frame:** the sum of the two.

It then GPU-profiles 20 frames and lists each kernel's and render pass's time per frame.

```sh
cmake --build <build> --target glfw3-harness
KOI_BACKEND=metal benchmarks/run.sh <build>               # all of them
KOI_BACKEND=metal benchmarks/run.sh <build> fast-path     # one
```

`FRAMES` and `PROFILE_FRAMES` set how many frames are timed and profiled.

## The benchmarks

| Benchmark | Harness scene | What it draws |
|---|---|---|
| `tiger` | `tiger` | The Ghostscript tiger (`tests/assets/svg`), filling the target. |
| `tigers` | `tigers` | Sixteen tigers, turning. |
| `paris30k` | `paris` | Paris 30k: about 30k paths, many of them abutting. |
| `fast-path` | `fast-path`, then the same with `--coarse`, and `fast-path-paths` | A UI: 30 panels with about 3,700 rects, 60 rect clips (nested scroll views, scrolling) and 60 blurred shadows. |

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

Apple M2 Max, Metal, 2026-12-21 (100 frames timed). The frame column is the
median frame time; the GPU column is the GPU time busy per frame, from profiling.

| Benchmark | Encode | Submit+GPU | Frame | GPU |
|---|---:|---:|---:|---:|
| tiger | 0.11 ms | 3.35 ms | 3.45 ms | 2.48 ms |
| tigers | 0.96 ms | 4.54 ms | 5.54 ms | 3.56 ms |
| paris30k | 11.75 ms | 6.13 ms | 17.88 ms | 7.26 ms |
| fast-path | 0.25 ms | 2.73 ms | 2.97 ms | 1.66 ms |
| fast-path, coarse rendering | 0.42 ms | 6.06 ms | 6.47 ms | 3.08 ms |
| fast-path, as paths | 0.47 ms | 10.45 ms | 10.91 ms | 10.10 ms |

On the UI scene, the fast path's frame is 2.2× faster than coarse rendering
and 3.7× faster than drawing the same shapes as paths.
