"""ManimGL scenes' last frames, drawn by ManimGL's shaders and by koivg,
compared.

    .venv-gl/bin/python tests/compare_gl.py [--backend gpu|cpu] [--out DIR] [scene ...]

Writes DIR/<scene>-gl.png, -koivg.png and -diff.png (the difference, x8),
and prints how much they differ. ManimGL's shaders antialias and join
strokes their own way, so these are compared loosely: the fraction of
pixels differing by more than 64.
"""

from __future__ import annotations

import argparse
import os
import sys
import tempfile
import time

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

# (ManimGL reads the command line when it's imported: ours first, then none)
_parser = argparse.ArgumentParser()
_parser.add_argument("--backend", default=os.environ.get("KOIVG_BACKEND", "gpu"))
_parser.add_argument("--out", default=os.path.join(tempfile.gettempdir(), "koivg-manimgl-compare"))
_parser.add_argument("--tolerance", type=float, default=0.01, help="the fraction of pixels allowed to differ by more than 64")
_parser.add_argument("scenes", nargs="*")
ARGS = _parser.parse_args()
sys.argv = sys.argv[:1]

import manimlib.scene.scene as scene_module  # noqa: E402
from manimlib import *  # noqa: E402,F403
from manimlib.camera.camera import Camera as GLCamera  # noqa: E402

from koivg_manim.gl import KoivgCamera  # noqa: E402


class Shapes(Scene):
    def construct(self):
        circle = Circle(radius=1.5, color=BLUE).set_fill(BLUE, opacity=0.5).shift(LEFT * 3)
        square = Square(side_length=2.5, color=YELLOW).set_fill(RED, opacity=0.8)
        triangle = Triangle(color=GREEN).scale(1.5).shift(RIGHT * 3.5).set_fill(GREEN, 0.3)
        arrow = Arrow(LEFT * 5 + DOWN * 3, RIGHT * 5 + DOWN * 2.5)
        self.add(circle, square, triangle, arrow)


class Plane(Scene):
    def construct(self):
        plane = NumberPlane()
        graph = plane.get_graph(lambda x: np.sin(x) * 2, color=YELLOW)
        self.add(plane, graph)


class Words(Scene):
    def construct(self):
        title = Text("koivg draws ManimGL", font_size=72)
        body = Text("Paths, fills, strokes and text.", font_size=36, color=GREY_A).next_to(title, DOWN)
        self.add(title, body)


class Gradient(Scene):
    def construct(self):
        ring = Circle(radius=2).set_stroke([BLUE, GREEN, YELLOW], width=12)
        fill = Square(3).set_fill([RED, PURPLE], 1).set_stroke(width=0).shift(RIGHT * 3)
        self.add(ring.shift(LEFT * 2.5), fill)


class Zoomed(Scene):
    # the frame moved and zoomed: strokes keep their width on screen
    def construct(self):
        self.add(NumberPlane(), Circle(color=RED).set_fill(RED, 0.5))
        self.frame.scale(0.5).shift(RIGHT + UP * 0.5)


class Tilted(Scene):
    # the frame turned in 3D: the plane in perspective
    def construct(self):
        self.add(NumberPlane(), Square(2, color=BLUE).set_fill(BLUE, 0.5))
        self.frame.reorient(20, 60)


def _image_path() -> str:
    # an image to draw, written once
    from PIL import Image

    path = os.path.join(tempfile.gettempdir(), "koivg-manimgl-image.png")
    if not os.path.exists(path):
        y, x = np.mgrid[0:64, 0:96]
        rgba = np.stack([x * 2.6, y * 4, 255 - x * 2.6, np.full_like(x, 255)], axis=2).astype(np.uint8)
        Image.fromarray(rgba).save(path)
    return path


class Images(Scene):
    # an image, flat and (the frame turned) in perspective
    def construct(self):
        self.add(ImageMobject(_image_path(), height=3).shift(LEFT * 3), Circle(color=YELLOW).set_fill(YELLOW, 0.4))
        self.add(ImageMobject(_image_path(), height=2).rotate(0.4, axis=UP).shift(RIGHT * 3))
        self.frame.reorient(10, 20)


SCENES = [Shapes, Plane, Words, Gradient, Zoomed, Tilted, Images]


def last_frame(scene_class, camera_class) -> tuple[np.ndarray, float]:
    scene_module.Camera = camera_class
    scene = scene_class(file_writer_config=dict(write_to_movie=False, save_last_frame=False, quiet=True))
    start = time.perf_counter()
    scene.run()
    scene.update_frame(force_draw=True)
    elapsed = time.perf_counter() - start
    image = np.array(scene.camera.get_image())
    return image, elapsed


def main() -> int:
    from PIL import Image

    args = ARGS
    os.environ["KOIVG_BACKEND"] = args.backend
    os.makedirs(args.out, exist_ok=True)
    failed = []
    for scene_class in SCENES:
        if args.scenes and scene_class.__name__ not in args.scenes:
            continue
        gl, gl_s = last_frame(scene_class, GLCamera)
        kv, kv_s = last_frame(scene_class, KoivgCamera)
        diff = np.abs(gl.astype(np.int16)[..., :3] - kv.astype(np.int16)[..., :3]).max(axis=2)
        far = float(np.mean(diff > 64))
        name = scene_class.__name__
        Image.fromarray(gl).save(os.path.join(args.out, f"{name}-gl.png"))
        Image.fromarray(kv).save(os.path.join(args.out, f"{name}-koivg.png"))
        Image.fromarray(np.clip(diff * 8, 0, 255).astype(np.uint8)).save(os.path.join(args.out, f"{name}-diff.png"))
        ok = far <= args.tolerance
        print(f"{name:10s} mean {diff.mean():6.3f}  >64: {far:7.4%}  gl {gl_s * 1000:7.1f} ms  koivg {kv_s * 1000:7.1f} ms  {'ok' if ok else 'DIFFERENT'}")
        if not ok:
            failed.append(name)
    print(f"images in {args.out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
