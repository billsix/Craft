# Vulkan renderer for the game

**Status:** in progress (branch `mipmapping-off-and-glslc`)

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

- Read `tasks/reference/adding-a-graphics-backend.md` first: the `gfx.h` contract, and
  the draw paths each milestone must cover.
- `src/vulkan_render.c` owns the instance, device, swapchain (recreated on resize),
  depth buffer, render pass and two frames in flight; it clears each frame, honours the
  scissor in `gfx_clear_*`, and keeps real host-visible vertex buffers with deferred
  deletion. It draws the sky and the blocks (step 4, 5 and 7 below); the other draw
  calls record nothing yet. `src/gui-vulkan.cpp` draws the ImGui overlay into its frame
  through `src/vulkan_render.h`.
- Test headless in the `craft` image: Mesa lavapipe under Xvfb (`mesa-vulkan-drivers`
  and `vulkan-tools` are in the image). For a check,
  `dnf install vulkan-validation-layers xdotool` inside the throwaway container and run
  with `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`; `xdotool key Escape` opens the
  overlay. Without a window manager `xdotool windowquit` does not close a GLFW window,
  so the shutdown path has not run headless.
- SPIR-V comes from `glslc`, in the image; Meson and CMake compile `shaders/vulkan/`
  into headers that `vulkan_render.c` includes (Open question 1). A `craft` image built
  before 2026-12-14 lacks `glslc`: `make image`, or `dnf install glslc` in a throwaway
  container.

## Progress

- **2026-12-14, milestones 1–3 (overnight batch, authorized by William Emerison Six
  <billsix@gmail.com>):**
  - The build was broken on `master`: `vulkan_render.h` pulled GL types through
    `gl_render.h`, and `gui-vulkan.cpp` called the ImGui Vulkan API of an older release.
    Now `-Dvulkan=true` builds under the `-Werror` gate with clang and gcc.
  - `src/gfx.h` replaced the 43 `#ifdef ENABLE_OPENGL_CORE_PROFILE_RENDERER` blocks in
    `main.c` (codemod `tasks/adhoc/vulkan-renderer/gfx_seam.py`); `gl_render.h` is gone,
    the GL helpers in `gl_render.c` are `static`.
  - Fixes on the way: `gui_cleanup` ran inside the per-mode loop, so after switching
    between online and offline the next frame used a destroyed ImGui context; it now
    runs once at exit, followed by `gfx_shutdown`. The Vulkan window had a hard-coded
    1280×720 size and the ImGui example title; it now uses `WINDOW_WIDTH`, `FULLSCREEN`
    and "Craft" like the GL one.
  - Verified: GL gated builds (clang, gcc), ASan and UBSan smoke, and a GL frame
    matching the earlier ones (fps counter only); the Vulkan build run on lavapipe with
    the validation layer printed no message, and the overlay drew (screenshot
    `build/shots/vk.png`, gitignored).
- **2026-12-14, milestones 4, 5 and 7 (William Emerison Six <billsix@gmail.com>'s
  go-ahead for glslc):**
  - `src/block_texture.{c,h}` took the block texture's CPU work out of `gl_render.c`
    (PNG decode, magenta to alpha, a layer per tile, colour bleed, alpha-weighted mips);
    the GL backend uploads through a callback, and a GL frame matched the one before the
    move (fps counter only, AE 0.49).
  - `shaders/vulkan/` holds GLSL 450 ports of the sky and block shaders, sharing a
    96-byte push-constant block; Meson and CMake compile them with `glslc -mfmt=c`.
  - `vulkan_render.c` creates the block texture array (5 mip levels) and the sky
    texture, a sky sampler and two block samplers (nearest; trilinear and, when the
    device has `samplerAnisotropy`, anisotropic), two descriptor sets that
    `do_mipmapping` chooses between, one pipeline layout and two pipelines (depth LESS,
    back faces culled, dynamic viewport and scissor, a negative viewport height for y
    up). `gfx_viewport`, `gfx_setup_render_chunks`, `gfx_render_chunk` and
    `gfx_render_sky` record real draws.
  - Verified: GL and Vulkan builds under the gate with clang and gcc; on lavapipe with
    the validation layer, the Vulkan frame shows the sky, terrain, fog and plant holes
    with no validation message, mipmapping off and on (on differs from off by AE 8693,
    as GL's does by 8769).

## Plan

1. [x] The Vulkan build compiles and links, `vulkan_render.c` and `gui-vulkan.cpp`
   inside the `-Werror` gate.
2. [x] Open a window and clear it each frame, the ImGui overlay drawn on top.
3. [x] One backend contract, `src/gfx.h`, instead of an `#ifdef` per call.
4. [x] Sky: SPIR-V for `sky_*`, a pipeline, the sky sphere and texture.
5. [x] Blocks: the `block_*` pipeline with depth, per-chunk vertex buffers, the atlas.
6. [ ] The rest: signs, players, text, item preview, wireframe, crosshair (logic op;
   Vulkan needs the `logicOp` device feature, else an inverting blend).
7. [x] Mipmapping parity with the GL backend: upload the same CPU-built layers and 5 mip
   levels into a 2D-array `VkImage`, and sample with a trilinear, anisotropic sampler
   (`tasks/reference/mipmapping-feasibility.md`). Move the layer and mip building out of
   `gl_render.c` so both backends share it.
8. [ ] Sub-allocate vertex buffers: one `vkAllocateMemory` per buffer hits
   `maxMemoryAllocationCount` (4096 on many drivers) with thousands of chunks.
9. [ ] Exercise the shutdown path (`gui_cleanup`, `gfx_shutdown`) under the validation
   layer: a window manager in the headless harness, or a quit key.

## Decisions

- Open question 1 (William Emerison Six <billsix@gmail.com>, 2026-12-14): `glslc` in the
  image, the shaders compiled to SPIR-V by Meson at build time.

## Open questions (answered)

1. Shader compilation: add `glslc` to the image (build-time SPIR-V), or link
   `libshaderc` and compile at run time? Recommendation: `glslc` in the image, shaders
   compiled by Meson.
