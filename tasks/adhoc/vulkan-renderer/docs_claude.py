"""Update Craft's CLAUDE.md for the gfx.h contract (one-shot)."""

import pathlib

path: pathlib.Path = pathlib.Path(__file__).resolve().parents[3] / "CLAUDE.md"
text: str = path.read_text()
for old, new in [
    (
        "| `gl_render.{c,h}` | OpenGL 3.3 core-profile backend (`gl_*` API) |\n"
        "| `vulkan_render.{c,h}` | Vulkan backend (`vulkan_*` API) — **WIP, see "
        "`tasks/vulkan-renderer.md`** |\n",
        "| `gfx.h` | the backend contract (`gfx_*`) that `main.c` draws through |\n"
        "| `gl_render.c` | OpenGL 3.3 core-profile backend |\n"
        "| `vulkan_render.{c,h}` | Vulkan backend — clears and draws the ImGui overlay, "
        "no game drawing yet; **WIP, see `tasks/vulkan-renderer.md`** |\n",
    ),
    (
        "`main.c` is written against a backend-agnostic API; CMake compiles exactly "
        "one backend\n(`gl_render.c` / `vulkan_render.c`, with matching `gui-gl.cpp` "
        "/ `gui-vulkan.cpp`).\nOpenGL is complete and the default; Vulkan is a "
        "scaffold (see Status). Deep mechanics —\nthe 30-function seam,",
        "`main.c` draws only through `src/gfx.h`; the build compiles exactly one "
        "backend that\ndefines it (`gl_render.c` / `vulkan_render.c`, with matching "
        "`gui-gl.cpp` /\n`gui-vulkan.cpp`), so there is no `#ifdef` per call. OpenGL "
        "is complete and the\ndefault; Vulkan clears and draws the overlay only (see "
        "Status). Deep mechanics —\nthe seam,",
    ),
]:
    assert text.count(old) == 1, old[:70]
    text = text.replace(old, new)
path.write_text(text)
print("done")
