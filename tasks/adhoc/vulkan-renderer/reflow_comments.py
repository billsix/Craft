"""Reword vulkan_render.c comments whose last line was a short fragment (one-shot)."""

import pathlib

path: pathlib.Path = (
    pathlib.Path(__file__).resolve().parents[3] / "src/vulkan_render.c"
)
text: str = path.read_text()
for old, new in [
    (
        "// The Vulkan graphics backend (see gfx.h). It owns the instance, device,\n"
        "// swapchain, depth buffer, render pass and frame pacing, and clears each frame.\n"
        "// Vertex buffers are real; the draw calls record nothing until the backend\n"
        "// has pipelines, which need the GLSL in shaders/ compiled to SPIR-V\n"
        "// (tasks/vulkan-renderer.md).\n",
        "// The Vulkan graphics backend (see gfx.h). It owns the instance, device,\n"
        "// swapchain, depth buffer, render pass and frame pacing, and clears each frame.\n"
        "// Vertex buffers are real. The draw calls record nothing until the backend\n"
        "// has pipelines, which need SPIR-V compiled from the GLSL in shaders/; the\n"
        "// plan is in tasks/vulkan-renderer.md.\n",
    ),
    (
        "// The OpenGL-style state that gfx_clear_color_buffer and\n"
        "// gfx_clear_depth_buffer honour: a scissor rectangle in pixels from the\n"
        "// bottom-left corner.\n",
        "// The scissor that gfx_clear_color_buffer and gfx_clear_depth_buffer\n"
        "// honour, as glClear does: a rectangle in pixels from the window's\n"
        "// bottom-left corner, used while scissor_enabled is set.\n",
    ),
    (
        "// The graphics queue family of device that can also present to the surface,\n"
        "// or UINT32_MAX.\n",
        "// Returns the graphics queue family of device that can also present to\n"
        "// the surface, or UINT32_MAX when it has none.\n",
    ),
    (
        "// Picks the first device that can draw to the surface, preferring a GPU to a\n"
        "// software rasterizer.\n",
        "// Picks a device that can draw to the surface: the first GPU, else\n"
        "// the first software rasterizer (lavapipe, in the container).\n",
    ),
    (
        "  // Black and the far plane, as gl_render.c's glClearColor and the GL\n"
        "  // default depth.\n",
        "  // Black, as gl_render.c sets glClearColor, and the far plane, the\n"
        "  // OpenGL default glClearDepth.\n",
    ),
    (
        "// The viewport takes effect once the backend has pipelines, which set it as\n"
        "// dynamic state.\n",
        "// Records nothing yet: the viewport will be dynamic state that each\n"
        "// pipeline bound by a draw call sets from these values.\n",
    ),
]:
    if new in text:
        continue
    assert text.count(old) == 1, old[:60]
    text = text.replace(old, new)
path.write_text(text)
print("done")
