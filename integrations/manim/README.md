# koivg for Manim

koivg draws Manim's frames: Manim Community's (in place of Cairo) and
ManimGL's (in place of its OpenGL shaders). Scenes run unchanged.

- `src/koivg_module.c` is `_koivg`, the shared core: a `Renderer` that draws
  frames of paths, images and pixel rects with koivg, on the GPU (koi:
  Metal, Vulkan or WebGPU) or the CPU, and reads each frame back into a
  numpy array.
- `koivg_manim/ce.py` is Manim Community's camera, and `koivg_manim/gl.py`
  is ManimGL's.

## Building

The module is built by koivg's CMake, with the Python that Manim runs on
(koicc compiles koivg's GPU kernels into it):

```sh
uv venv --python 3.12 integrations/manim/.venv-ce
uv pip install --python integrations/manim/.venv-ce/bin/python manim
cmake -B build-release -DKOIVG_MANIM=ON \
  -DPython3_EXECUTABLE=$PWD/integrations/manim/.venv-ce/bin/python
cmake --build build-release --target _koivg
```

That writes `koivg_manim/_koivg.cpython-312-*.so`. The same module serves
ManimGL in a venv of the same Python (`.venv-gl`: `manimgl`, and
`setuptools<81` for its `pkg_resources`). Put `integrations/manim` on
`PYTHONPATH`.

## Using it

Manim Community:

```python
import koivg_manim.ce
koivg_manim.ce.use()          # every scene: its camera class, drawn by koivg

# or one scene
from koivg_manim.ce import KoivgCamera, koivg_camera
class MyScene(Scene):
    def __init__(self, **kwargs):
        super().__init__(camera_class=KoivgCamera, **kwargs)
# (ThreeDCamera, MovingCamera, ...: koivg_camera(ThreeDCamera))
```

ManimGL:

```python
import koivg_manim.gl
koivg_manim.gl.use()          # before scenes are made
```

`KOIVG_BACKEND=cpu` draws on the CPU; the GPU is the default.

## What it draws

Manim Community, as Cairo draws it:
- vectorized mobjects: fills, strokes (joins and caps), background strokes,
  gradients and sheen, text;
- images (in 3D, in perspective, on their plane) and point clouds;
- `ThreeDCamera`'s projection, depth order and shading, and
  `MovingCamera`'s frame.

Mobjects with a background image are drawn by Cairo, onto the same pixels.

ManimGL, as its shaders draw it:
- vectorized mobjects and images, projected as its shaders project them
  (its frame zoomed, moved or turned in 3D);
- a render group's fills, then its strokes.

Per-point stroke colors are drawn a curve at a time, from each curve's start
color to its end's. Per-point fill colors become one gradient, and per-point
widths their mean. Surfaces and dot clouds aren't drawn yet (it warns once).

## Testing

```sh
cd integrations/manim
.venv-ce/bin/python tests/compare_ce.py [--backend cpu]   # against Cairo
.venv-gl/bin/python tests/compare_gl.py [--backend cpu]   # against ManimGL
.venv-ce/bin/python tests/bench_ce.py                     # timed against Cairo
```

The comparisons render each scene's last frame both ways and write the two
images and their difference. A scene fails when more than a few pixels
differ by more than antialiasing would explain.
