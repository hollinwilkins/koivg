"""Manim Community animations rendered with Cairo and with koivg, timed.

    .venv-ce/bin/python tests/bench_ce.py [--quality high_quality] [--backend gpu|cpu]

Renders each scene (frames only: no video written) with each camera,
alternating, and prints each one's best time of the runs and per frame.
"""

from __future__ import annotations

import argparse
import os
import sys
import tempfile
import time

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

from manim import *  # noqa: E402,F403
from manim import tempconfig  # noqa: E402

from koivg_manim.ce import KoivgCamera  # noqa: E402


class Moving(Scene):
    # a static plane (an image after the first frame) under moving shapes
    def construct(self):
        self.add(NumberPlane())
        shapes = VGroup(*[
            RegularPolygon(n, color=c).set_fill(c, 0.5).scale(0.8).shift(RIGHT * (i * 2.4 - 6))
            for i, (n, c) in enumerate(zip(range(3, 9), [RED, ORANGE, YELLOW, GREEN, BLUE, PURPLE]))
        ])
        self.play(Rotate(shapes, PI), run_time=1.5)
        self.play(shapes.animate.arrange_in_grid(2, 3).scale(1.3), run_time=1.5)


class Text(Scene):
    # text written out: many glyphs, changing
    def construct(self):
        lines = VGroup(*[
            MarkupText(f"Line {i}: the quick brown fox jumps over the lazy dog", font_size=28) for i in range(8)
        ]).arrange(DOWN, aligned_edge=LEFT)
        self.play(Write(lines), run_time=3)


class Field(Scene):
    # many small mobjects all moving: a vector field's arrows
    def construct(self):
        field = ArrowVectorField(lambda p: np.array([np.sin(p[1]), np.cos(p[0]), 0]))
        self.add(field)
        self.play(field.animate.rotate(PI / 2), run_time=3)


SCENES = [Moving, Text, Field]


def render(scene_class, camera_class, quality: str, media: str) -> tuple[float, int]:
    with tempconfig({
        "quality": quality,
        "media_dir": media,
        "disable_caching": True,
        "write_to_movie": False,
        "verbosity": "ERROR",
        "progress_bar": "none",
    }):
        scene = scene_class(camera_class=camera_class)
        start = time.perf_counter()
        scene.render()
        return time.perf_counter() - start, scene.renderer.num_plays and scene.renderer.time


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--quality", default="high_quality")
    parser.add_argument("--backend", default=os.environ.get("KOIVG_BACKEND", "gpu"))
    parser.add_argument("--runs", type=int, default=2)
    parser.add_argument("scenes", nargs="*")
    args = parser.parse_args()
    os.environ["KOIVG_BACKEND"] = args.backend
    media = tempfile.mkdtemp(prefix="koivg-manim-bench-")
    with tempconfig({"quality": args.quality}):
        from manim import config

        fps, size = config.frame_rate, f"{config.pixel_width}x{config.pixel_height}"
    print(f"{args.quality}: {size} at {fps:g} fps, best of {args.runs}")
    for scene_class in SCENES:
        if args.scenes and scene_class.__name__ not in args.scenes:
            continue
        best = {}
        frames = 0
        for run in range(args.runs):
            order = [("cairo", Camera), ("koivg", KoivgCamera)]
            for name, camera in order if run % 2 == 0 else order[::-1]:
                seconds, duration = render(scene_class, camera, args.quality, media)
                frames = round(duration * fps)
                best[name] = min(best.get(name, seconds), seconds)
        c, k = best["cairo"], best["koivg"]
        print(f"{scene_class.__name__:8s} {frames:4d} frames  cairo {c:6.2f} s ({c / frames * 1000:6.1f} ms/frame)  "
              f"koivg {k:6.2f} s ({k / frames * 1000:6.1f} ms/frame)  {c / k:5.2f}x")
    return 0


if __name__ == "__main__":
    sys.exit(main())
