"""koivg backends for Manim.

The shared core is :class:`Renderer` (the ``_koivg`` extension): frames of
paths drawn by koivg and read back as RGBA8. Each Manim has an adapter:

- Manim Community: :mod:`koivg_manim.ce` (``KoivgCamera``, or
  ``koivg_manim.ce.use()`` to make every scene's camera one).
- ManimGL: :mod:`koivg_manim.gl`.
"""

from ._koivg import Renderer

__all__ = ["Renderer"]
