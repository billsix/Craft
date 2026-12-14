# Adding a graphics backend to Craft

What a new renderer (Vulkan, Metal, Direct3D) has to provide, and where it plugs in.
States what is true of the code as of 2026-12-14; the per-backend work is in
`tasks/vulkan-renderer.md`, `tasks/metal-renderer-investigation.md` and
`tasks/d3d-renderer-investigation.md`.

## The seam is `#ifdef`s, not a function table

`src/gl_render.h` declares about 30 `gl_*` functions (buffers, shaders, textures, one
setup and one draw call per kind of thing drawn). `src/vulkan_render.h` declares the
same set with a `vulkan_` prefix. Nothing selects between them at run time: `main.c`
calls the `gl_*` functions directly, each call inside
`#ifdef ENABLE_OPENGL_CORE_PROFILE_RENDERER` (43 blocks). In any other build those calls
compile away, so the game logic runs and draws nothing.

A backend therefore needs both halves:

1. **Its own `*_render.{c,h}`** implementing the contract.
2. **Calls from `main.c`.** Either a matching `#ifdef ENABLE_<BACKEND>_RENDERER` beside
   each GL block, or, better before a second backend lands, one dispatch layer
   (`render_*` functions or a struct of function pointers that `main.c` calls, one
   implementation per backend). The `TODO.md` roadmap this doc replaced already named
   that layer "main.c's graphics_renderer struct"; it was never written.

The GL-specific types (`GLuint` buffers, `GLint` uniform locations in the
`*_Attributes` structs of `main.h`) leak into shared code. A backend that is not GL has
to keep `gl_render.h` out of its build and give `Chunk.buffer`/`sign_buffer` a meaning
of its own (they are `uint32_t` handles).

## What every draw path needs

| Thing drawn | GL setup + draw | Shader pair (`shaders/`) | Data |
| -- | -- | -- | -- |
| Chunks | `gl_setup_render_chunks`, `gl_render_chunk` | `block_*` | per-chunk VBO, 10 floats a vertex; block atlas + sky texture; fog, daylight, ambient occlusion uniforms |
| Signs | `gl_setup_render_signs`, `gl_render_signs`, `gl_render_sign` | `text_*` | per-chunk sign VBO; sign font |
| Players | `gl_setup_render_players`, `gl_render_player` | `block_*` | a cube per player |
| Sky | `gl_render_sky` | `sky_*` | sphere VBO; sky texture |
| Wireframe, crosshairs, lines | `gl_render_wireframe`, `gl_render_crosshairs`, `gl_draw_lines` | `line_*` | small dynamic VBOs; logic-op invert for the crosshair |
| Text, item preview | `gl_render_text`, `gl_render_item`, `gl_render_plant`, `gl_render_cube` | `text_*`, `block_*` | dynamic VBOs, orthographic matrix |

Plus the frame: viewport, clear colour and depth, scissor, the four textures loaded from
`textures/` (`gl_initiliaze_textures`), and the ImGui overlay through the backend's
`gui-<backend>.cpp` (`gui.cpp`, the panel contents, is shared).

## Build wiring

- **Meson** (`meson.build`, Linux): the boolean options `opengl` and `vulkan`, exactly
  one on; the backend's `src/` files join the gated `craft_src` library, its `deps/`
  ImGui backend joins `craft`. A new backend adds an option and a branch there.
- **CMake** (`CMakeLists.txt`, Windows/macOS): `ENABLE_<BACKEND>_RENDERER` options and
  the `IMGUI_RENDERERS` source set.
- **Shaders:** the GL backend reads GLSL 330 at run time. Vulkan needs SPIR-V (compiled
  at build time with `glslc` or `glslangValidator`, neither in the image as of
  2026-12-14); Metal needs MSL and D3D HLSL, or a cross-compiler (SPIRV-Cross).

## Platform constraints

- **Vulkan:** Linux and Windows natively, macOS through MoltenVK. GLFW creates the
  surface (`GLFW_CLIENT_API = GLFW_NO_API`, `glfwCreateWindowSurface`). Testable in the
  container headless with Mesa's lavapipe (software Vulkan) under Xvfb.
- **Metal:** macOS only; Objective-C or the C++ `metal-cpp` headers; GLFW gives the
  `NSWindow`, the backend attaches a `CAMetalLayer`. Not testable in the Linux container.
- **Direct3D 11/12:** Windows only; GLFW gives the `HWND`. Not testable in the container.
