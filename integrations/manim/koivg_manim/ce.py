"""Manim Community drawn by koivg: a camera whose vectorized mobjects koivg
draws instead of Cairo, as Cairo would (the same paths, fills, strokes and
gradients, in the same order, onto the same pixel array).

    from koivg_manim.ce import KoivgCamera

    class Scene(manim.Scene):
        def __init__(self, **kwargs):
            super().__init__(camera_class=KoivgCamera, **kwargs)

or, for every scene, ``koivg_manim.ce.use()`` before rendering.

koivg draws a frame's vectorized mobjects, images and point clouds in one
frame of its own, over the pixel array Manim starts it with (a clear when
that's the background color; an image uploaded once when it's an
animation's static image). Mobjects it doesn't draw (vectorized mobjects
with a background image) are drawn by Cairo's camera as before, onto the
same pixel array, between.
"""

from __future__ import annotations

import itertools
import os
import zlib
from collections import OrderedDict

import numpy as np
from manim.camera.camera import Camera
from manim.constants import CapStyleType, LineJointType
from manim.mobject.types.image_mobject import AbstractImageMobject
from manim.mobject.types.point_cloud_mobject import PMobject
from manim.mobject.types.vectorized_mobject import VMobject
from PIL import Image

from ._koivg import Renderer

# images kept uploaded (the least recently drawn freed past this)
_IMAGES_KEPT = 64

# Cairo's (manim.camera.camera's maps): koivg's 0 bevel, 1 miter, 2 round
_JOINS = {
    LineJointType.AUTO: 1,
    LineJointType.ROUND: 2,
    LineJointType.BEVEL: 0,
    LineJointType.MITER: 1,
}
# koivg's 0 butt, 1 square, 2 round
_CAPS = {
    CapStyleType.AUTO: 0,
    CapStyleType.ROUND: 2,
    CapStyleType.BUTT: 0,
    CapStyleType.SQUARE: 1,
}


class KoivgCamera(Camera):
    """A Manim camera whose vectorized mobjects koivg draws.

    backend: "gpu" (koi's: Metal, Vulkan or WebGPU) or "cpu"; by default
    KOIVG_BACKEND's, else "gpu".
    """

    def __init__(self, *args, backend: str | None = None, **kwargs):
        self.koivg_backend = backend or os.environ.get("KOIVG_BACKEND", "gpu")
        self._koivg = None
        self._koivg_images: OrderedDict = OrderedDict()
        # what the pixel array holds now, for the next frame's start: the
        # background color ("clear"), an image kept as it is ("image", with
        # it), or pixels drawn since ("pixels")
        self._koivg_start: tuple = ("pixels", None)
        self._koivg_open = False
        super().__init__(*args, **kwargs)

    def _koivg_renderer(self) -> Renderer:
        size = (self.pixel_width, self.pixel_height)
        if self._koivg is None or self._koivg.size != size:
            if self._koivg is not None:
                self._koivg.close()
            self._koivg = Renderer(size[0], size[1], self.koivg_backend)
            self._koivg_images.clear()
        return self._koivg

    # the frame's start, as Cairo's would have it

    def reset(self):
        super().reset()
        rgba = self.background[0, 0]
        plain = self.background_image is None and int(rgba[3]) == 255
        self._koivg_start = ("clear", rgba) if plain else ("image", self.background)
        return self

    def set_frame_to_background(self, background) -> None:
        super().set_frame_to_background(background)
        self._koivg_start = ("image", background)

    def _koivg_begin(self) -> Renderer:
        renderer = self._koivg_renderer()
        kind, what = self._koivg_start
        if kind == "clear":
            r, g, b, _ = (int(v) for v in what)
            renderer.begin((r / 255.0, g / 255.0, b / 255.0, 1.0))
        elif kind == "image":
            # (kept referenced in _koivg_start: its id is the key while it lives)
            renderer.begin((0.0, 0.0, 0.0, 0.0), np.ascontiguousarray(what), id(what))
        else:
            renderer.begin((0.0, 0.0, 0.0, 0.0), self.pixel_array)
        renderer.set_transform(*self._koivg_transform())
        self._koivg_tolerance = None
        self._koivg_open = True
        return renderer

    def _koivg_end(self) -> None:
        if not self._koivg_open:
            return
        self._koivg_open = False
        self._koivg.end(self.pixel_array)
        self._koivg_start = ("pixels", None)

    def _koivg_transform(self) -> tuple[float, ...]:
        # Cairo's: the frame's units to the pixel array's pixels
        pw, ph = self.pixel_width, self.pixel_height
        fw, fh = self.frame_width, self.frame_height
        fc = self.frame_center
        return (
            pw / fw,
            0.0,
            0.0,
            -(ph / fh),
            (pw / 2) - fc[0] * (pw / fw),
            (ph / 2) + fc[1] * (ph / fh),
        )

    def _koivg_paint(self, rgbas: np.ndarray, vmobject) -> tuple:
        if len(rgbas) == 1:
            r, g, b, a = rgbas[0]
            return (float(r), float(g), float(b), float(a))
        points = self.transform_points_pre_display(vmobject, vmobject.get_gradient_start_and_end_points())
        (x0, y0), (x1, y1) = points[0][:2], points[1][:2]
        return ("linear", float(x0), float(y0), float(x1), float(y1), np.ascontiguousarray(rgbas, dtype=np.float64))

    def _koivg_stroke(self, vmobject, background: bool):
        width = vmobject.get_stroke_width(background)
        if width == 0:
            return None
        rgbas = self.get_stroke_rgbas(vmobject, background=background)
        return (
            "stroke",
            float(width * self.cairo_line_width_multiple),
            _JOINS.get(vmobject.joint_type, 1),
            _CAPS.get(vmobject.cap_style, 0),
            self._koivg_paint(rgbas, vmobject),
        )

    def _koivg_draw(self, renderer: Renderer, vmobject) -> None:
        # as display_vectorized: the background stroke, the fill, the stroke
        points = self.transform_points_pre_display(vmobject, vmobject.points)
        if len(points) < 4:
            return
        ops = []
        background = self._koivg_stroke(vmobject, True)
        if background is not None:
            ops.append(background)
        fill = self.get_fill_rgbas(vmobject)
        if (fill[0, 3] > 0) if len(fill) == 1 else fill[:, 3].any():
            ops.append(("fill", self._koivg_paint(fill, vmobject)))
        stroke = self._koivg_stroke(vmobject, False)
        if stroke is not None:
            ops.append(stroke)
        if not ops:
            return
        tolerance = vmobject.tolerance_for_point_equality
        if tolerance != self._koivg_tolerance:
            renderer.set_closed_tolerance(tolerance, 1.0e-5)
            self._koivg_tolerance = tolerance
        # (its subpaths split as Manim splits them, in _koivg)
        if points.dtype != np.float64 or not points.flags.c_contiguous:
            points = np.ascontiguousarray(points, dtype=np.float64)
        renderer.draw(points, None, ops)

    def _koivg_image(self, renderer: Renderer, image_mobject) -> None:
        pixels = np.ascontiguousarray(image_mobject.get_pixel_array(), dtype=np.uint8)
        if pixels.ndim != 3 or pixels.shape[2] != 4:
            pixels = np.ascontiguousarray(Image.fromarray(pixels).convert("RGBA"))
        # (an image changed in place changes its sample: uploaded again)
        sample = pixels.reshape(-1)[:: max(1, pixels.size // 4096)]
        key = (id(pixels), pixels.shape, zlib.crc32(sample.tobytes()))
        entry = self._koivg_images.get(key)
        if entry is None:
            entry = (renderer.image(pixels), pixels)
            self._koivg_images[key] = entry
            while len(self._koivg_images) > _IMAGES_KEPT:
                _, (handle, _) = self._koivg_images.popitem(last=False)
                self._koivg_stale.append(handle)
        else:
            self._koivg_images.move_to_end(key)
        # its corners (0, 0), (w, 0), (0, h), (w, h) where Cairo's camera puts
        # them (in perspective, a ThreeDCamera's: drawn on that plane)
        corners = self.points_to_subpixel_coords(image_mobject, image_mobject.points)[:4]
        smooth = image_mobject.resampling_algorithm != Image.Resampling.NEAREST
        renderer.draw_image_quad(entry[0], tuple((float(x), float(y)) for x, y in corners), smooth)

    def _koivg_points(self, renderer: Renderer, pmobject) -> None:
        # as display_point_cloud: each point a square of whole pixels
        points = pmobject.points
        if len(points) == 0:
            return
        coords = self.points_to_pixel_coords(pmobject, points).astype(np.float64)
        thickness = int(self.adjusted_thickness(pmobject.stroke_width))
        low, high = -thickness // 2 + 1, thickness // 2 + 1
        rects = np.empty((len(coords), 4))
        rects[:, 0] = coords[:, 0] + low
        rects[:, 1] = coords[:, 1] + low
        rects[:, 2] = coords[:, 0] + high
        rects[:, 3] = coords[:, 1] + high
        rgbas = np.asarray(pmobject.rgbas, dtype=np.float64)
        colors = np.ascontiguousarray(np.resize(rgbas, (len(coords), 4)))
        renderer.draw_rects(rects, colors)

    def capture_mobjects(self, mobjects, **kwargs) -> None:
        # one frame of koivg's for what it draws, Cairo's camera between
        mobjects = self.get_mobjects_to_display(mobjects, **kwargs)
        self._koivg_stale = []
        renderer = None
        try:
            for group_type, group in itertools.groupby(mobjects, self.type_or_raise):
                group = list(group)
                if group_type is VMobject:
                    for image, batch in itertools.groupby(group, lambda vm: vm.get_background_image()):
                        if image:
                            self._koivg_end()
                            self.display_multiple_background_colored_vmobjects(batch, self.pixel_array)
                            continue
                        renderer = renderer if self._koivg_open else self._koivg_begin()
                        for vmobject in batch:
                            self._koivg_draw(renderer, vmobject)
                elif group_type is AbstractImageMobject:
                    renderer = renderer if self._koivg_open else self._koivg_begin()
                    for image_mobject in group:
                        self._koivg_image(renderer, image_mobject)
                elif group_type is PMobject:
                    renderer = renderer if self._koivg_open else self._koivg_begin()
                    for pmobject in group:
                        self._koivg_points(renderer, pmobject)
                else:
                    self._koivg_end()
                    self.display_funcs[group_type](group, self.pixel_array)
                    self._koivg_start = ("pixels", None)
        finally:
            self._koivg_end()
            for handle in self._koivg_stale:
                self._koivg.free_image(handle)


_VARIANTS: dict = {}


def koivg_camera(camera_class: type = Camera) -> type:
    """camera_class drawn by koivg: KoivgCamera for Camera; for its
    subclasses (ThreeDCamera, MovingCamera, ...), a class of both, theirs
    first (they project, sort and shade, then call on: koivg draws)."""
    if camera_class is Camera or issubclass(camera_class, KoivgCamera):
        return KoivgCamera if camera_class is Camera else camera_class
    variant = _VARIANTS.get(camera_class)
    if variant is None:
        variant = type(f"Koivg{camera_class.__name__}", (camera_class, KoivgCamera), {})
        _VARIANTS[camera_class] = variant
    return variant


def use(backend: str | None = None) -> None:
    """Makes every Scene's camera koivg's: its camera_class (its own default,
    Camera, ThreeDCamera, MovingCamera, ...) drawn by koivg."""
    import inspect

    import manim

    if backend is not None:
        os.environ["KOIVG_BACKEND"] = backend
    init = manim.Scene.__init__
    if getattr(init, "_koivg", False):
        return

    def scene_init(self, *args, **kwargs):
        # (a subclass's default, as its __init__ would pass it)
        camera_class = kwargs.pop("camera_class", None)
        if camera_class is None:
            for cls in type(self).__mro__:
                parameter = inspect.signature(cls.__init__).parameters.get("camera_class") if "__init__" in vars(cls) else None
                if parameter is not None and parameter.default is not inspect.Parameter.empty:
                    camera_class = parameter.default
                    break
        init(self, *args, camera_class=koivg_camera(camera_class or Camera), **kwargs)

    scene_init._koivg = True
    manim.Scene.__init__ = scene_init
