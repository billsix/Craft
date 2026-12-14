# Vulkan renderer for the game

**Status:** in progress

**Priority:** 6

**Difficulty:** 8

**Created:** 2026-12-14 (William Emerison Six <billsix@gmail.com>), split from the
archived `tasks/archive/2026/12/14/graphics-backends-vulkan-metal-d3d.md`; absorbs the
Vulkan roadmap that was in `TODO.md`.

## BLUF

Make Craft render its world through Vulkan, in milestones that each run: a window that
clears, then the sky, then the blocks, then everything the GL backend draws. Done means
a `-Dvulkan=true` build plays like the OpenGL one.

## Context

- Read `tasks/reference/adding-a-graphics-backend.md` first: the seam is `#ifdef`s in
  `main.c`, and the draw paths each milestone must cover.
- `src/vulkan_render.c` is empty stubs. `src/gui-vulkan.cpp` brings up a Vulkan device,
  swapchain and command buffers for the ImGui overlay, written against an older ImGui
  Vulkan backend API.
- The Vulkan build was broken on `master` as of 2026-12-14: `vulkan_render.h` pulls in
  GL types through `gl_render.h`, and `gui-vulkan.cpp` calls
  `ImGui_ImplVulkanH_CreateOrResizeWindow` and `ImGui_ImplVulkan_Init` with the
  argument lists of an older ImGui.
- Test headless in the `craft` image: Mesa's lavapipe under Xvfb (the image installs `vulkan-tools`; check that
  `mesa-vulkan-drivers`, which provides lavapipe, is in it too). SPIR-V needs `glslc` or `glslangValidator`, not
  in the image: add one to the image (a permanent dependency of this backend, so it needs
  the maintainer's yes) or compile the shaders at run time with `libshaderc`.

## Plan

1. [ ] The Vulkan build compiles and links, `vulkan_render.c` and `gui-vulkan.cpp`
   inside the `-Werror` gate (their `NULL`s become `nullptr` in the C++).
2. [ ] Open a window and clear it each frame, the ImGui overlay drawn on top.
3. [ ] A dispatch layer so `main.c` calls one `render_*` API instead of `#ifdef` per
   call (see the reference doc).
4. [ ] Sky: SPIR-V for `sky_*`, a pipeline, the sky sphere and texture.
5. [ ] Blocks: the `block_*` pipeline with depth, per-chunk vertex buffers, the atlas.
6. [ ] The rest: signs, players, text, item preview, wireframe, crosshair (logic op).
7. [ ] Mipmapping parity with the GL backend (`tasks/implement-mipmapping-texture-array.md`).

## Open questions

1. Shader compilation: add `glslc` to the image (build-time SPIR-V), or link
   `libshaderc` and compile at run time? Recommendation: `glslc` in the image, shaders
   compiled by Meson.
