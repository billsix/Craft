"""Bring Craft's docs in line with the gfx.h backend contract (one-shot)."""

import pathlib
import re

root: pathlib.Path = pathlib.Path(__file__).resolve().parents[3]


def replace(relative: str, old: str, new: str) -> None:
    """Replace one exact occurrence of a text in a repository file.

    Args:
        relative: The file's path from the repository root.
        old: The text, which must occur exactly once.
        new: Its replacement.
    """
    path: pathlib.Path = root / relative
    text: str = path.read_text()
    assert text.count(old) == 1, (relative, old[:60])
    path.write_text(text.replace(old, new))


# Contract functions keep their GL bodies in gl_render.c under gfx_ names.
# A doc mention of one of the contract functions in backticks, e.g. "`gl_render_sky`":
# group 1 is the name after "gl_".
renamed: re.Pattern[str] = re.compile(
    r"`gl_(gen_buffer|gen_faces|render_chunk|setup_render_chunks|"
    r"setup_render_signs|render_signs|render_sign|setup_render_players|"
    r"render_player|render_sky|render_wireframe|render_crosshairs|draw_lines|"
    r"render_text|render_item|render_plant|render_cube|viewport)`",
)
for relative in [
    "tasks/reference/opengl-draw-overhead-and-azdo.md",
    "tasks/azdo-renderer-multidraw-indirect.md",
]:
    path: pathlib.Path = root / relative
    path.write_text(renamed.sub(r"`gfx_\1`", path.read_text()))

replace(
    "tasks/reference/architecture-overview.md",
    """- **The seam:** `gl_render.h` / `vulkan_render.h` are the **same 30-function contract**
  (viewport/clear, buffer/shader/program/texture setup, `*_render_chunk`,
  signs/players/sky/lines/text/…). Selection is two-level: the CMake option decides
  which TU compiles, and each file's whole body is wrapped in `#ifdef ENABLE_*_RENDERER`
  (`gl_render.c:25…691`, `vulkan_render.c:25…127`). `gui.cpp` (panel content) compiles
  unconditionally; only the backend gui (`gui-gl.cpp`/`gui-vulkan.cpp`) is swapped.
""",
    """- **The seam:** `src/gfx.h` is the backend contract (init/shutdown, begin/end frame,
  viewport/clear/scissor, buffers, one setup and draw call per kind of thing drawn), all
  `gfx_*`. `gl_render.c` and `vulkan_render.c` each define the whole set and the build
  links exactly one, so `main.c` has no `#ifdef` per call. Each backend file's body is
  also wrapped in `#ifdef ENABLE_*_RENDERER`. `gui.cpp` (panel content) compiles
  unconditionally; only the backend gui (`gui-gl.cpp`/`gui-vulkan.cpp`) is swapped. See
  `tasks/reference/adding-a-graphics-backend.md`.
""",
)
replace(
    "tasks/reference/architecture-overview.md",
    "use). Buffers: `gl_gen_buffer` (`:79`) / `gl_gen_faces` (frees CPU data, `:90`).",
    "use). Buffers: `gfx_gen_buffer` / `gfx_gen_faces` (frees CPU data).",
)
replace(
    "tasks/reference/architecture-overview.md",
    "  `gl_render_chunk` binds it and the chunk VBO per draw.",
    "  `gfx_render_chunk` binds it and the chunk VBO per draw.",
)
replace(
    "tasks/reference/architecture-overview.md",
    """- **`db_worker_start`** — declared `()` (`db.h:53`) but defined `(char *path)`
  (`db.c:499`); the arg is unused. K&R-style empty-paren decl hides the mismatch.
- **`vulkan_viewport`** param order differs between header (`vulkan_render.h:26`) and
  impl (`vulkan_render.c:51`) — latent, harmless while the body is a stub.
""",
    "",
)
replace(
    "tasks/reference/architecture-overview.md",
    "  `gl_render_chunk`), `tasks/explain-threading-and-cpp-decision.md`",
    "  `gfx_render_chunk`), `tasks/explain-threading-and-cpp-decision.md`",
)
replace(
    "README.md",
    """In this fork all of the above is reached through a backend-agnostic API (`gl_render.h` /
`vulkan_render.h`); `main.c` does not call OpenGL directly, so a second backend (Vulkan,
eventually Metal) can be dropped in by implementing the same functions.""",
    """In this fork all of the above is reached through a backend-agnostic API (`src/gfx.h`);
`main.c` does not call OpenGL directly, so a second backend (Vulkan, eventually Metal)
can be dropped in by implementing the same functions.""",
)
print("done")
