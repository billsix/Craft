"""Rewrite the seam section of the add-a-backend reference doc for gfx.h (one-shot)."""

import pathlib
import re

path: pathlib.Path = (
    pathlib.Path(__file__).resolve().parents[3]
    / "tasks/reference/adding-a-graphics-backend.md"
)
text: str = path.read_text()
start: int = text.index("## The seam is `#ifdef`s, not a function table")
end: int = text.index("## What every draw path needs")
text = (
    text[:start]
    + """## The seam: `src/gfx.h`, one backend linked

`src/gfx.h` declares the contract, all `gfx_*`: `gfx_init`/`gfx_shutdown`,
`gfx_begin_frame`/`gfx_end_frame` (the end presents), viewport, clears and scissor,
buffers (`uint32_t` handles, 0 is none), and one setup and one draw call per kind of
thing drawn. `main.c` calls only these. `gl_render.c` and `vulkan_render.c` each define
the whole set, and the build compiles exactly one of them, so the choice is made at
link time with no function pointers and no `#ifdef` around calls (since 2026-12-14;
`main.c` had 43 such blocks before).

A new backend therefore needs:

1. **A `<backend>_render.c` defining every `gfx_*` function**, its body inside
   `#ifdef ENABLE_<BACKEND>_RENDERER`. Coordinates passed to `gfx_viewport` and
   `gfx_scissor` count from the bottom-left as in OpenGL; Vulkan, Metal and Direct3D
   count from the top, so the backend flips y. `gfx_gen_faces` must free its `data`.
2. **A `gui-<backend>.cpp`** implementing `gui.h` for Dear ImGui. It draws into the
   frame the backend is recording, so the backend exposes what the ImGui renderer
   needs (for Vulkan, `vulkan_render.h`: the device, the render pass, and the command
   buffer of the frame being recorded).
3. **Window hints in the window creation of `main.c`**, the one place left with a
   renderer `#ifdef` (GL asks for a core context; the others for `GLFW_NO_API`).

The `*_Attributes` structs in `main.h` hold GL program and uniform handles; only
`gl_render.c` uses them.

"""
    + text[end:]
)
for old, new in [
    ("| Thing drawn | GL setup + draw |", "| Thing drawn | Setup + draw |"),
    (
        "`textures/` (`gl_initiliaze_textures`), and",
        "`textures/` (in `gfx_init`), and",
    ),
]:
    assert text.count(old) == 1, old
    text = text.replace(old, new)
# Backticked render-contract names, e.g. "`gl_render_signs`", "`gl_setup_render_chunks`"
# or "`gl_draw_lines`", become "`gfx_...`" (group 1 is the name after "gl_").
text = re.sub(
    r"`gl_((?:setup_)?render_\w+|draw_lines)`",
    r"`gfx_\1`",
    text,
)
# Lists every backticked "gl_" name left, e.g. "`gl_load_program", to check the result.
print(re.findall(r"`gl_\w+", text))
path.write_text(text)
print("done")
