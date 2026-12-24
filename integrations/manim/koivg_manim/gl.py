"""ManimGL drawn by koivg: a camera whose frames koivg draws instead of
ManimGL's shaders: vectorized mobjects (fills, strokes) and images.

    import koivg_manim.gl
    koivg_manim.gl.use()          # before scenes are made: their cameras
    # then render as usual (manimgl scene.py Scene -w)

Points are projected as ManimGL's shaders project them (its view matrix,
then its perspective), each control point, and the curves drawn between
them on the target, as its shaders draw them. A render group draws its
mobjects' fills, then their strokes (strokes first with stroke_behind).

Per-point colors are drawn as a gradient through the anchors (ManimGL
interpolates them along each curve), per-point widths as their mean. Other
mobjects (surfaces, dot clouds) aren't drawn yet: koivg warns once.
"""

from __future__ import annotations

import os
import warnings
from collections import OrderedDict

import numpy as np
from manimlib.camera.camera import Camera
from manimlib.constants import FRAME_HEIGHT, FRAME_WIDTH
from manimlib.mobject.types.image_mobject import ImageMobject
from manimlib.mobject.types.vectorized_mobject import VMobject
from PIL import Image

from ._koivg import Renderer

# ManimGL's joint types (0 none, 1 auto, 2 bevel, 3 miter) as koivg's (0
# bevel, 1 miter, 2 round)
_JOINS = {0: 0, 1: 1, 2: 0, 3: 1}
_IMAGES_KEPT = 64


class KoivgCamera(Camera):
    """A ManimGL camera whose frames koivg draws (backend "gpu" or "cpu"; by
    default KOIVG_BACKEND's, else "gpu")."""

    def __init__(self, *args, backend: str | None = None, **kwargs):
        self.koivg_backend = backend or os.environ.get("KOIVG_BACKEND", "gpu")
        self._koivg = None
        self._koivg_pixels = None
        self._koivg_images: OrderedDict = OrderedDict()
        self._koivg_warned: set = set()
        super().__init__(*args, **kwargs)

    def _koivg_renderer(self) -> Renderer:
        width, height = self.get_pixel_shape()
        if self._koivg is None or self._koivg.size != (width, height):
            if self._koivg is not None:
                self._koivg.close()
            self._koivg = Renderer(width, height, self.koivg_backend)
            self._koivg_pixels = np.zeros((height, width, 4), dtype=np.uint8)
            self._koivg_images.clear()
        return self._koivg

    # projection: ManimGL's emit_gl_Position, then NDC to pixels (y down)

    def _koivg_projector(self):
        frame = self.frame
        view = np.asarray(frame.get_view_matrix(), dtype=np.float64)
        rescale = np.array([2.0 / FRAME_WIDTH, 2.0 / FRAME_HEIGHT, frame.get_scale() / frame.get_focal_distance()])
        width, height = self.get_pixel_shape()
        # view space units per world unit (its scale: uniform)
        view_scale = float(np.linalg.norm(view[0, :3]))

        def project(points: np.ndarray, fixed: float) -> tuple[np.ndarray, float]:
            p = np.asarray(points, dtype=np.float64)
            q = p @ view[:3, :3].T + view[:3, 3]
            if fixed:
                q = q * (1.0 - fixed) + p * fixed
            q = q * rescale
            w = 1.0 - q[:, 2]
            out = np.empty((len(p), 2))
            out[:, 0] = (q[:, 0] / w + 1.0) * (0.5 * width)
            out[:, 1] = (1.0 - q[:, 1] / w) * (0.5 * height)
            # pixels a world unit, at the points' mean depth
            scale = (view_scale * (1.0 - fixed) + fixed) * rescale[0] * 0.5 * width / max(float(np.mean(w)), 1e-6)
            return out, scale

        return project

    @staticmethod
    def _koivg_uniform(rgbas: np.ndarray) -> bool:
        return len(rgbas) == 1 or bool(np.all(rgbas == rgbas[0]))

    def _koivg_fill_paint(self, rgbas: np.ndarray, pixels: np.ndarray) -> tuple:
        first = rgbas[0]
        if self._koivg_uniform(rgbas):
            return (float(first[0]), float(first[1]), float(first[2]), float(first[3]))
        # (ManimGL interpolates its fill's colors over triangles: a gradient
        # from the first anchor to the anchor whose color is furthest from it)
        anchors = rgbas[::2]
        far = int(np.argmax(np.abs(anchors - first).sum(axis=1)))
        (x0, y0), (x1, y1) = pixels[0], pixels[2 * far]
        if abs(x1 - x0) + abs(y1 - y0) < 1e-6:
            return (float(first[0]), float(first[1]), float(first[2]), float(first[3]))
        stops = np.ascontiguousarray([first, anchors[far]], dtype=np.float64)
        return ("linear", float(x0), float(y0), float(x1), float(y1), stops)

    def _koivg_path(self, vmobject, project):
        points = vmobject.get_points()
        if len(points) < 3:
            return None
        fixed = float(vmobject.uniforms.get("is_fixed_in_frame", 0.0))
        pixels, scale = project(points, fixed)
        ends = vmobject.get_subpath_end_indices()
        starts = np.concatenate([[0], ends[:-1] + 2])
        splits = np.ascontiguousarray(np.stack([starts, ends + 1], axis=1), dtype=np.int64)
        return pixels, splits, scale

    def _koivg_fill(self, renderer: Renderer, vmobject, path) -> None:
        rgbas = vmobject.data["fill_rgba"]
        if not np.any(rgbas[:, 3] > 0):
            return
        pixels, splits, _ = path
        renderer.draw(pixels, splits, [("fill", self._koivg_fill_paint(rgbas, pixels))], 1)

    def _koivg_stroke(self, renderer: Renderer, vmobject, path) -> None:
        rgbas = vmobject.data["stroke_rgba"]
        widths = vmobject.data["stroke_width"]
        if not np.any(rgbas[:, 3] > 0) or not np.any(widths > 0):
            return
        pixels, splits, scale = path
        # ManimGL's: 0.01 a unit, scaled with the frame's zoom unless
        # scale_stroke_with_zoom (then fixed on screen)
        zoom = float(vmobject.uniforms.get("scale_stroke_with_zoom", 0.0))
        frame_scale = self.frame.get_scale()
        width = 0.01 * float(np.mean(widths)) * (frame_scale * (1.0 - zoom) + zoom) * scale
        join = _JOINS.get(int(vmobject.uniforms.get("joint_type", 1)), 1)
        if self._koivg_uniform(rgbas):
            r, g, b, a = (float(v) for v in rgbas[0])
            renderer.draw(pixels, splits, [("stroke", width, join, 0, (r, g, b, a))], 1)
        else:
            # (along the path: each curve from its start's color to its end's)
            colors = np.ascontiguousarray(rgbas, dtype=np.float64)
            renderer.draw(pixels, splits, [("stroke_each", width, join, 0, colors)], 1)

    def _koivg_image(self, renderer: Renderer, image_mobject, project) -> None:
        image = image_mobject.image.convert("RGBA")
        key = (id(image_mobject.image), image.size)
        entry = self._koivg_images.get(key)
        if entry is None:
            pixels = np.ascontiguousarray(np.asarray(image, dtype=np.uint8))
            entry = (renderer.image(pixels), image_mobject.image)
            self._koivg_images[key] = entry
            while len(self._koivg_images) > _IMAGES_KEPT:
                _, (handle, _) = self._koivg_images.popitem(last=False)
                self._koivg_stale.append(handle)
        else:
            self._koivg_images.move_to_end(key)
        fixed = float(image_mobject.uniforms.get("is_fixed_in_frame", 0.0))
        corners, _ = project(image_mobject.get_points()[:4], fixed)
        # its points: UL, DL, UR, DR (the image's (0, 0), (0, h), (w, 0),
        # (w, h)); in perspective, drawn on that plane
        ul, dl, ur, dr = ((float(x), float(y)) for x, y in corners)
        renderer.draw_image_quad(entry[0], (ul, ur, dl, dr), True)

    def capture(self, *mobjects) -> None:
        renderer = self._koivg_renderer()
        self._koivg_stale = []
        r, g, b, a = (float(v) for v in self.background_rgba)
        renderer.begin((r, g, b, a))
        renderer.set_transform(1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
        project = self._koivg_projector()
        try:
            for group in mobjects:
                members = [m for m in group.get_family() if m.has_points()]
                vmobjects = [m for m in members if isinstance(m, VMobject)]
                paths = [(m, self._koivg_path(m, project)) for m in vmobjects]
                paths = [(m, p) for m, p in paths if p is not None]
                behind = bool(vmobjects) and bool(vmobjects[0].stroke_behind)
                if behind:
                    for m, p in paths:
                        self._koivg_stroke(renderer, m, p)
                for m, p in paths:
                    self._koivg_fill(renderer, m, p)
                if not behind:
                    for m, p in paths:
                        self._koivg_stroke(renderer, m, p)
                for m in members:
                    if isinstance(m, ImageMobject):
                        self._koivg_image(renderer, m, project)
                    elif not isinstance(m, VMobject) and type(m).__name__ not in self._koivg_warned:
                        self._koivg_warned.add(type(m).__name__)
                        warnings.warn(f"koivg_manim: {type(m).__name__} isn't drawn by koivg yet")
        finally:
            renderer.end(self._koivg_pixels)
            for handle in self._koivg_stale:
                renderer.free_image(handle)

    # the frame, as ManimGL's framebuffer gives it (rows bottom to top)

    def get_raw_fbo_data(self, dtype: str = "f1") -> bytes:
        if self._koivg_pixels is None:
            self._koivg_renderer()
        flipped = self._koivg_pixels[::-1]
        if dtype == "f4":
            return np.ascontiguousarray(flipped, dtype=np.float32).__truediv__(255.0).astype(np.float32).tobytes()
        return np.ascontiguousarray(flipped).tobytes()

    def get_image(self) -> Image.Image:
        if self._koivg_pixels is None:
            self._koivg_renderer()
        return Image.fromarray(self._koivg_pixels, "RGBA")

    def get_pixel_array(self) -> np.ndarray:
        if self._koivg_pixels is None:
            self._koivg_renderer()
        return self._koivg_pixels.astype(self.pixel_array_dtype)


def use(backend: str | None = None) -> None:
    """Makes every Scene's camera a KoivgCamera (ManimGL's scenes make a
    Camera of manimlib.scene.scene's)."""
    import manimlib.scene.scene as scene_module

    if backend is not None:
        os.environ["KOIVG_BACKEND"] = backend
    scene_module.Camera = KoivgCamera
