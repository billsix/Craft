"""Update Craft's docs for the mipmapped block texture array (one-shot)."""

import pathlib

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


reference: pathlib.Path = root / "tasks/reference/mipmapping-feasibility.md"
text: str = reference.read_text()
start: int = text.index("## Current state (verified)")
end: int = text.index("## Why naive mipmapping is NOT a drop-in")
text = (
    text[:start]
    + """## What the OpenGL backend does (since 2026-12-14)

Options (c), (d) and (e) below, built so the atlas and its authoring convention stay
as they are:

- **The atlas stays one PNG.** `textures/texture.png` is still 256×256, 16×16 tiles of
  16×16 texels, magenta marking holes. `gl_load_block_texture_array` (`gl_render.c`)
  splits it at load time into a `GL_TEXTURE_2D_ARRAY` of 256 layers, one per tile.
- **Magenta becomes alpha at load.** Exact `(255, 0, 255)` texels get alpha 0 before
  any mip level is built; `block_fragment.glsl` discards on `alpha < 0.5`.
- **Mip levels are built on the CPU, not by `glGenerateMipmap`.** Each of the 5 levels
  (16, 8, 4, 2, 1 texels) averages 2×2 blocks weighted by alpha, so a transparent texel
  adds none of its colour. `bleed_tile_colors` then gives every transparent texel the
  colour of its opaque neighbours. Without that, trilinear filtering blended black (or
  magenta) into the edges of grass and leaves and drew dark rings, seen in the first
  test frame.
- **No vertex format change.** `block_vertex.glsl` turns the atlas coordinate into a
  layer (`floor(uv * 16)`) and an in-tile coordinate. That needs every UV kept inside
  its tile, so `make_plant` (`cube.c`) now uses the same 1/2048 inset as `make_cube`.
  Its old `a = 0, b = s` put far-edge vertices on the next tile's boundary.
- **Filtering:** magnification stays `GL_NEAREST`, so near blocks keep hard pixels.
  Minification is `GL_LINEAR_MIPMAP_LINEAR` with anisotropy up to 16× (GL 4.6) when
  `do_mipmapping` is set; else `GL_NEAREST` as before. `do_mipmapping` is the
  "Mipmapping" checkbox in the ImGui panel (Escape, Rendering Suppression tab),
  default on. With it off, a frame matches the pre-array renderer except along a few
  texel boundaries: the layer coordinate `uv * 16 - tile` rounds differently from
  `uv * 256` exactly on a boundary, where either texel is right.
- **Cloud detection** (`color == vec3(1.0)`) still works per texel: averages of pure
  white stay exactly white.
- **Not covered:** `sign.png` stays `GL_NEAREST` without mips (sign text is read up
  close); the Vulkan backend has no textures yet (`tasks/vulkan-renderer.md`). Alpha
  testing thins foliage a little at distance, the usual cost of alpha-tested mips.

The analysis below explains why the array and the alpha were needed; it describes the
code before 2026-12-14.

## Before 2026-12-14 (the state the analysis below starts from)

- **Block atlas:** `textures/texture.png` = **256×256 RGBA**, a **16×16 grid of
  16×16-pixel tiles** (`s = 0.0625 = 1/16` in UV). Tile index → `(du,dv) =
  (tile%16, tile/16) * s`.
- **Filtering:** `GL_NEAREST` for both min and mag, one mip level, no anisotropy.
- **An anti-bleed UV inset** in `make_cube`: `a = 1/2048`, `b = s − 1/2048`, 1/8 of a
  texel. It reduces bleed at the base level under NEAREST and does nothing at coarser
  mip levels.

"""
    + text[end:]
)
text = text.replace(
    "**Reference document** — is mipmapping the block texture possible, and at what cost?",
    "**Reference document** — how the block texture is mipmapped (implemented\n"
    "2026-12-14), and the analysis that chose the method.",
)
reference.write_text(text)

replace(
    "CLAUDE.md",
    "- **`tasks/reference/mipmapping-feasibility.md`** — whether the block atlas can be\n"
    "  mipmapped: verdict is \"not a drop-in\" (atlas bleed + color-key transparency both fight\n",
    "- **`tasks/reference/mipmapping-feasibility.md`** — how the block atlas is mipmapped\n"
    "  (a texture array built at load, magenta turned into alpha, CPU-built mips) and why\n"
    "  the naive way is not a drop-in (atlas bleed + color-key transparency both fight\n",
)
print("done")
replace(
    "CLAUDE.md",
    "Metal, Direct3D) must provide: the `#ifdef` seam in `main.c`, the draw paths, build",
    "Metal, Direct3D) must provide: the `src/gfx.h` contract, the draw paths, build",
)
replace(
    "tasks/reference/architecture-overview.md",
    """- **Textures** (`gl_initiliaze_textures:281-310`): block atlas + sign use `GL_NEAREST`
  min/mag (`:287-288,307-308`); font + sky use `GL_LINEAR`; **no mipmaps anywhere** (no
  `glGenerateMipmap`) — see `tasks/mipmapping-investigation.md`. Upload via lodepng
  decode + `flip_image_vertical` + `glTexImage2D(GL_RGBA)` (`:150-164`).""",
    """- **Textures** (`gl_initiliaze_textures`): the block atlas loads as a
  `GL_TEXTURE_2D_ARRAY`, one layer per tile with 5 CPU-built mip levels, magenta turned
  into alpha (`gl_load_block_texture_array`; trilinear + anisotropic when the ImGui
  "Mipmapping" box is on, the default) — see `tasks/reference/mipmapping-feasibility.md`.
  Sign uses `GL_NEAREST`; font + sky use `GL_LINEAR`. Other textures upload via lodepng
  decode + `flip_image_vertical` + `glTexImage2D(GL_RGBA)` (`gl_load_png_texture`).""",
)
replace(
    "tasks/reference/architecture-overview.md",
    "`tasks/mipmapping-investigation.md` (no mipmaps, `GL_NEAREST` atlas),",
    "`tasks/reference/mipmapping-feasibility.md` (the mipmapped texture array),",
)
print("more done")
