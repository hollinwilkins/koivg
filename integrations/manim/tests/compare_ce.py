"""Manim Community scenes' last frames, drawn by Cairo and by koivg, compared.

    .venv-ce/bin/python tests/compare_ce.py [--backend gpu|cpu] [--out DIR] [scene ...]

Writes DIR/<scene>-cairo.png, -koivg.png and -diff.png (the difference, x8),
and prints how many pixels differ and by how much. Fails (exit 1) when a
scene differs by more than the tolerance (antialiasing differs a little).
"""

from __future__ import annotations

import argparse
import os
import sys
import tempfile
import time

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

from manim import *  # noqa: E402,F403
from manim import config, tempconfig  # noqa: E402

from koivg_manim.ce import koivg_camera  # noqa: E402


class Shapes(Scene):
    def construct(self):
        circle = Circle(radius=1.5, color=BLUE).set_fill(BLUE, opacity=0.5).shift(LEFT * 3)
        square = Square(side_length=2.5, color=YELLOW).set_fill(RED, opacity=0.8)
        triangle = Triangle(color=GREEN).scale(1.5).shift(RIGHT * 3.5).set_fill(GREEN, 0.3)
        arrow = Arrow(LEFT * 5 + DOWN * 3, RIGHT * 5 + DOWN * 2.5, color=WHITE)
        self.add(circle, square, triangle, arrow)


class Gradients(Scene):
    def construct(self):
        a = Rectangle(width=5, height=2).set_fill(opacity=1).set_color_by_gradient(BLUE, PURPLE, RED).shift(UP * 1.5)
        b = Circle(radius=1.2).set_stroke(width=12).set_color([YELLOW, GREEN]).shift(DOWN * 1.8 + LEFT * 2)
        c = Star(color=ORANGE).set_fill(ORANGE, 1).set_sheen(0.6, DR).shift(DOWN * 1.8 + RIGHT * 2.5)
        self.add(a, b, c)


class Strokes(Scene):
    def construct(self):
        lines = VGroup()
        for i, (join, cap) in enumerate([
            (LineJointType.MITER, CapStyleType.BUTT),
            (LineJointType.ROUND, CapStyleType.ROUND),
            (LineJointType.BEVEL, CapStyleType.SQUARE),
        ]):
            path = VMobject(stroke_width=30, color=[TEAL, BLUE, PURPLE][i])
            path.set_points_as_corners([LEFT * 2 + UP, ORIGIN + DOWN, RIGHT * 2 + UP])
            path.joint_type = join
            path.cap_style = cap
            lines.add(path.shift(LEFT * 4.5 + RIGHT * 4.5 * i))
        dashed = DashedVMobject(Circle(radius=1.3, color=WHITE, stroke_width=6), num_dashes=24).shift(DOWN * 2)
        self.add(lines, dashed)


class Plane(Scene):
    def construct(self):
        plane = NumberPlane()
        graph = plane.plot(lambda x: np.sin(x) * 2, color=YELLOW, stroke_width=6)
        self.add(plane, graph)


class Words(Scene):
    def construct(self):
        title = Text("koivg draws Manim", font_size=72, gradient=(BLUE, GREEN))
        body = Text("Paths, fills, strokes and text,\nthe same as Cairo.", font_size=36, color=GREY_A).next_to(title, DOWN)
        self.add(title, body)


class Opacity(Scene):
    def construct(self):
        for i, color in enumerate([RED, GREEN, BLUE]):
            disc = Circle(radius=1.6).set_fill(color, 0.5).set_stroke(WHITE, 4, opacity=0.6)
            disc.shift(rotate_vector(UP * 1.0, i * TAU / 3))
            self.add(disc)
        self.add(Square(5).set_stroke(YELLOW, 20, opacity=0.3).set_fill(opacity=0))


class Animated(Scene):
    # the last frame of an animation: drawn over the static mobjects' image
    def construct(self):
        self.add(NumberPlane().set_opacity(0.4))
        square = Square(color=BLUE).set_fill(BLUE, 0.6)
        self.play(Transform(square, Circle(color=RED).set_fill(RED, 0.6)), run_time=0.5)
        self.play(square.animate.shift(RIGHT * 2).scale(1.5), run_time=0.5)


class Images(Scene):
    # images (smooth and nearest, turned), between vectorized mobjects
    def construct(self):
        y, x = np.mgrid[0:64, 0:96]
        rgba = np.stack([x * 2.6, y * 4, 255 - x * 2.6, np.full_like(x, 255)], axis=2).astype(np.uint8)
        self.add(Square(6).set_fill(BLUE_E, 1).set_stroke(width=0))
        smooth = ImageMobject(rgba).scale(2).rotate(0.3).shift(LEFT * 3)
        nearest = ImageMobject(rgba).scale(2).shift(RIGHT * 3)
        nearest.set_resampling_algorithm(RESAMPLING_ALGORITHMS["nearest"])
        self.add(smooth, nearest, Circle(1, color=YELLOW).set_fill(YELLOW, 0.5))


class Points(Scene):
    # point clouds: squares of whole pixels
    def construct(self):
        cloud = PMobject(stroke_width=6)
        t = np.linspace(0, TAU, 400)
        cloud.add_points(np.stack([3 * np.cos(t), 2 * np.sin(3 * t), np.zeros_like(t)], axis=1), color=YELLOW)
        self.add(Circle(2.5, color=BLUE), cloud)


class ThreeD(ThreeDScene):
    # ThreeDCamera's projection, depth order and shading, drawn by koivg
    def construct(self):
        self.set_camera_orientation(phi=65 * DEGREES, theta=-50 * DEGREES)
        axes = ThreeDAxes(x_range=[-3, 3], y_range=[-3, 3], z_range=[-2, 2])
        surface = Surface(
            lambda u, v: axes.c2p(u, v, 0.6 * np.sin(u) * np.cos(v)),
            u_range=[-3, 3], v_range=[-3, 3], resolution=(16, 16),
        ).set_fill_by_checkerboard(BLUE_D, BLUE_E, opacity=0.8)
        sphere = Sphere(radius=0.8, resolution=(12, 12)).shift(OUT * 1.2 + RIGHT * 1.5).set_color(RED)
        self.add(axes, surface, sphere)


class Moving(MovingCameraScene):
    # MovingCamera's frame, zoomed onto part of the scene
    def construct(self):
        self.add(NumberPlane(), Circle(color=YELLOW).set_fill(YELLOW, 0.4))
        self.camera.frame.scale(0.5).move_to(RIGHT + UP * 0.5)


class ImageIn3D(ThreeDScene):
    # an image in perspective: Cairo's PIL warp, koivg's projected plane
    def construct(self):
        self.set_camera_orientation(phi=60 * DEGREES, theta=-30 * DEGREES)
        y, x = np.mgrid[0:64, 0:96]
        rgba = np.stack([x * 2.6, y * 4, 255 - x * 2.6, np.full_like(x, 255)], axis=2).astype(np.uint8)
        self.add(ImageMobject(rgba).scale(3), ThreeDAxes())


SCENES = [Shapes, Gradients, Strokes, Plane, Words, Opacity, Animated, Images, Points, ThreeD, Moving, ImageIn3D]


def last_frame(scene_class, camera_class, media_dir: str) -> tuple[np.ndarray, float]:
    with tempconfig({
        "quality": "medium_quality",
        "media_dir": media_dir,
        "disable_caching": True,
        "write_to_movie": False,
        "save_last_frame": False,
        "verbosity": "ERROR",
        "progress_bar": "none",
    }):
        scene = scene_class(camera_class=camera_class)
        start = time.perf_counter()
        scene.render()
        elapsed = time.perf_counter() - start
        return np.array(scene.renderer.get_frame()), elapsed


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--backend", default=os.environ.get("KOIVG_BACKEND", "gpu"))
    parser.add_argument("--out", default=os.path.join(tempfile.gettempdir(), "koivg-manim-compare"))
    parser.add_argument("--tolerance", type=float, default=0.002, help="the fraction of pixels allowed to differ by more than 32")
    parser.add_argument("scenes", nargs="*")
    args = parser.parse_args()
    os.environ["KOIVG_BACKEND"] = args.backend
    os.makedirs(args.out, exist_ok=True)
    media = tempfile.mkdtemp(prefix="koivg-manim-media-")
    failed = []
    for scene_class in SCENES:
        if args.scenes and scene_class.__name__ not in args.scenes:
            continue
        # (the scene's own camera class, and koivg's of it)
        import inspect

        default = Camera
        for cls in scene_class.__mro__:
            parameter = inspect.signature(cls.__init__).parameters.get("camera_class") if "__init__" in vars(cls) else None
            if parameter is not None and parameter.default is not inspect.Parameter.empty:
                default = parameter.default
                break
        cairo, cairo_s = last_frame(scene_class, default, media)
        koivg, koivg_s = last_frame(scene_class, koivg_camera(default), media)
        diff = np.abs(cairo.astype(np.int16) - koivg.astype(np.int16)).max(axis=2)
        far = float(np.mean(diff > 32))
        name = scene_class.__name__
        Image.fromarray(cairo).save(os.path.join(args.out, f"{name}-cairo.png"))
        Image.fromarray(koivg).save(os.path.join(args.out, f"{name}-koivg.png"))
        Image.fromarray(np.clip(diff * 8, 0, 255).astype(np.uint8)).save(os.path.join(args.out, f"{name}-diff.png"))
        ok = far <= args.tolerance
        print(f"{name:10s} max {int(diff.max()):3d}  mean {diff.mean():6.3f}  >32: {far:7.4%}  "
              f"cairo {cairo_s * 1000:7.1f} ms  koivg {koivg_s * 1000:7.1f} ms  {'ok' if ok else 'DIFFERENT'}")
        if not ok:
            failed.append(name)
    print(f"images in {args.out}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
