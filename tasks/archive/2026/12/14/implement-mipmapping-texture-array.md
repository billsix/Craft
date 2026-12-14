# Mipmapping via a texture array + real alpha + anisotropy (done 2026-12-14, OpenGL)

The OpenGL backend mipmaps the block texture without cross-tile bleed or pink fringes.
Requested by William Emerison Six <billsix@gmail.com> on 2026-12-14 during the overnight
batch: "see if you can do the mipmapping thing in OpenGL and vulkan … they use this
shade of pink for a dropped fragment. I'm fine if you break up the source texture". That
answered both open questions of the 2026-08-27 draft: mipmap, and drop the colour key in
favour of alpha. How it works, and the analysis behind it, is in
`tasks/reference/mipmapping-feasibility.md`.

## What changed

- `src/gl_render.c`:
  - `gl_load_block_texture_array` splits the 256×256 atlas into a 256-layer
    `GL_TEXTURE_2D_ARRAY` at load and turns exact magenta into alpha 0.
  - It builds the 5 mip levels with alpha-weighted averaging (`downsample_tile`) and
    fills transparent texels with neighbouring colour (`bleed_tile_colors`).
  - `gl_apply_block_filter` switches between trilinear + anisotropic and nearest when
    the ImGui "Mipmapping" box (`do_mipmapping`, default on) changes.
- `shaders/block_vertex.glsl` derives the layer and in-tile coordinate from the atlas
  UV, so the vertex format, `cube.c`'s face UVs and `item.c` did not change.
  `shaders/block_fragment.glsl` samples the array and discards on alpha.
- `src/cube.c`: `make_plant` got the 1/2048 UV inset `make_cube` already had. Its
  far-edge UVs sat on the next tile's boundary, which the per-vertex layer needs to
  avoid, and which could sample the neighbour tile's edge column under `GL_NEAREST`.
- Kept the authoring convention: the PNG still uses magenta; no art changed.

## Decisions

- **Mips built on the CPU, not by `glGenerateMipmap`.** The box filter would average the
  transparent texels' colour into visible edges. The first test frame with only alpha
  weighting still showed dark rings in tall grass, from bilinear filtering within a
  level against black transparent texels; filling them with neighbour colour removed the
  rings.
- **Magnification stays `GL_NEAREST`**, so blocks near the camera keep hard pixels; only
  distant, minified texels blend.
- **`sign.png` not converted:** sign text is read up close, where mips do not apply.

## Verification

In the `craft` image:

- Gated builds green under clang and gcc; ASan and UBSan smoke green.
- No GL debug-output errors in the run log.
- Headless frames under Mesa llvmpipe:
  - With the toggle off, the frame matches the pre-array renderer apart from a few
    texel-boundary lines, where `uv * 16 - tile` and `uv * 256` round differently, plus
    the plant edges and the fps counter.
  - With it on, about 1.4% of pixels differ, all at distance.
  - Comparison image: `build/shots/compare-far.png` (gitignored; toggle off on top, on
    below).
- The look is the maintainer's call: `tasks/mipmapping-experiment-and-decide.md`.
- Vulkan has no textures yet; its parity is step 7 of `tasks/vulkan-renderer.md`.
