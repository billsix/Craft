# Adding a graphics backend to Craft

What a new renderer (Vulkan, Metal, Direct3D) has to provide, and where it plugs in.
States what is true of the code as of 2026-12-14; the per-backend work is in
`tasks/vulkan-renderer.md`, `tasks/metal-renderer-investigation.md` and
`tasks/d3d-renderer-investigation.md`.

## The seam: `src/gfx.h`, one backend linked

`src/gfx.h` declares the contract, all `gfx_*`: `gfx_init`/`gfx_shutdown`,
`gfx_begin_frame`/`gfx_end_frame` (the end presents), viewport, clears and scissor,
buffers (`uint32_t` handles, 0 is none), and one setup and one draw call per kind of
thing drawn. `main.c` calls only these. `gl_render.c` and `vulkan_render.c` each define
the whole set, and the build compiles exactly one of them, so the choice is made at link
time with no function pointers and no `#ifdef` around calls (since 2026-12-14; `main.c`
had 43 such blocks before).

A new backend therefore needs:

1. **A `<backend>_render.c` defining every `gfx_*` function**, its body inside
   `#ifdef ENABLE_<BACKEND>_RENDERER`. Coordinates passed to `gfx_viewport` and
   `gfx_scissor` count from the bottom-left as in OpenGL; Vulkan, Metal and Direct3D
   count from the top, so the backend flips y. `gfx_gen_faces` must free its `data`.
2. **A `gui-<backend>.cpp`** implementing `gui.h` for Dear ImGui. It draws into the
   frame the backend is recording, so the backend exposes what the ImGui renderer needs
   (for Vulkan, `vulkan_render.h`: the device, the render pass, and the command buffer
   of the frame being recorded).
3. **Window hints in the window creation of `main.c`**, the one place left with a
   renderer `#ifdef` (GL asks for a core context; the others for `GLFW_NO_API`).

The `*_Attributes` structs in `main.h` hold GL program and uniform handles; only
`gl_render.c` uses them.

## What every draw path needs

| Thing drawn | Setup + draw | Shader pair (`shaders/`) | Data |
| -- | -- | -- | -- |
| Chunks | `gfx_setup_render_chunks`, `gfx_render_chunk` | `block_*` | per-chunk VBO, 10 floats a vertex; block atlas + sky texture; fog, daylight, ambient occlusion uniforms |
| Signs | `gfx_setup_render_signs`, `gfx_render_signs`, `gfx_render_sign` | `text_*` | per-chunk sign VBO; sign font |
| Players | `gfx_setup_render_players`, `gfx_render_player` | `block_*` | a cube per player |
| Sky | `gfx_render_sky` | `sky_*` | sphere VBO; sky texture |
| Wireframe, crosshairs, lines | `gfx_render_wireframe`, `gfx_render_crosshairs`, `gfx_draw_lines` | `line_*` | small dynamic VBOs; logic-op invert for the crosshair |
| Text, item preview | `gfx_render_text`, `gfx_render_item`, `gfx_render_plant`, `gfx_render_cube` | `text_*`, `block_*` | dynamic VBOs, orthographic matrix |

Plus the frame: viewport, clear colour and depth, scissor, the four textures loaded from
`textures/` (in `gfx_init`), and the ImGui overlay through the backend's
`gui-<backend>.cpp` (`gui.cpp`, the panel contents, is shared).

## Build wiring

- **Meson** (`meson.build`, Linux): the boolean options `opengl` and `vulkan`, exactly
  one on; the backend's `src/` files join the gated `craft_src` library, its `deps/`
  ImGui backend joins `craft`. A new backend adds an option and a branch there.
- **CMake** (`CMakeLists.txt`, Windows/macOS): `ENABLE_<BACKEND>_RENDERER` options and
  the `IMGUI_RENDERERS` source set.
- **Shaders:** the GL backend reads GLSL 330 at run time. The Vulkan backend's GLSL 450
  shaders live in `shaders/vulkan/`; the build compiles each with `glslc -mfmt=c` (from
  the image's `glslc` package) into a C-array header that `vulkan_render.c` includes, so
  the binary carries its SPIR-V. They share one push-constant block
  (`shaders/vulkan/constants.glsl`) holding the GL shaders' uniforms, and remap clip
  depth from OpenGL's [-1, 1] to Vulkan's [0, 1]; a negative viewport height keeps y up.
  Metal needs MSL and D3D HLSL, or a cross-compiler (SPIRV-Cross).
- **Textures:** `src/block_texture.{c,h}` builds the block texture's layers and mip
  levels on the CPU for every backend; a backend only uploads what its callback is
  handed.

## Platform constraints

- **Vulkan:** Linux and Windows natively, macOS through MoltenVK. GLFW creates the
  surface (`GLFW_CLIENT_API = GLFW_NO_API`, `glfwCreateWindowSurface`). Testable in the
  container headless with Mesa's lavapipe (software Vulkan) under Xvfb.
- **Metal:** macOS only; Objective-C or the C++ `metal-cpp` headers; GLFW gives the
  `NSWindow`, the backend attaches a `CAMetalLayer`. Not testable in the Linux
  container.
- **Direct3D 11/12:** Windows only; GLFW gives the `HWND`. Not testable in the
  container.
