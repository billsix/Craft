"""Route main.c's drawing through the gfx.h contract instead of #ifdef'd gl_ calls.

main.c: each `#ifdef ENABLE_OPENGL_CORE_PROFILE_RENDERER` block that guards only
gl_ calls loses its guard; gl_X( becomes gfx_X(; GLuint becomes uint32_t; the
three GL init calls become gfx_init(); the frame is bracketed by
gfx_begin_frame()/gfx_end_frame(); gui_cleanup moves out of the per-mode loop.
gl_render.c: the contract functions are renamed gfx_ with neutral parameter
types, the backend's own helpers become static, and gfx_init, gfx_shutdown,
gfx_begin_frame and gfx_end_frame are added. Idempotent: every edit is skipped
when its old text is gone.
"""

import pathlib
import re

src: pathlib.Path = pathlib.Path(__file__).resolve().parents[3] / "src"

CONTRACT: list[str] = [
    "viewport",
    "clear_depth_buffer",
    "clear_color_buffer",
    "enable_scissor_test",
    "disable_scissor_test",
    "scissor",
    "gen_buffer",
    "del_buffer",
    "gen_faces",
    "setup_render_chunks",
    "render_chunk",
    "draw_triangles_3d_text",
    "setup_render_signs",
    "render_signs",
    "render_sign",
    "setup_render_players",
    "render_player",
    "render_sky",
    "draw_lines",
    "render_wireframe",
    "render_text",
    "render_item",
    "render_plant",
    "render_cube",
    "render_crosshairs",
]


def replace_once(text: str, old: str, new: str) -> str:
    """Replace old with new if old is present, once.

    Args:
        text: The file contents.
        old: Text that occurs at most once.
        new: Its replacement.

    Returns:
        The edited contents, or text unchanged when old is absent.
    """
    if old in new and new in text:
        return text
    assert text.count(old) <= 1, old[:60]
    return text.replace(old, new)


def rename_contract(text: str) -> str:
    """Rename every contract function gl_X to gfx_X.

    Args:
        text: A source file's contents.

    Returns:
        The contents with the contract calls and definitions renamed.
    """
    # A call or definition of a contract function, e.g. "gl_render_sky(": group 1 is the
    # name after "gl_" (one of CONTRACT); it becomes "gfx_" plus the name.
    pattern: re.Pattern[str] = re.compile(
        r"\bgl_(" + "|".join(CONTRACT) + r")\(",
    )
    return pattern.sub(r"gfx_\1(", text)


def edit_main(text: str) -> str:
    """Apply the main.c half of the change.

    Args:
        text: main.c's contents.

    Returns:
        The edited contents.
    """
    text = replace_once(
        text,
        "    if (-1 == gl_graphics_loader_init()) {\n"
        "      return -1;\n"
        "    }\n"
        "    gl_initiliaze_global_state();\n"
        "    gl_initiliaze_textures();\n",
        "    if (-1 == gfx_init()) {\n      return -1;\n    }\n",
    )
    # One "#ifdef ENABLE_OPENGL_CORE_PROFILE_RENDERER" block with no nested "#" line,
    # through its "#endif": group 1 is the body, which replaces the whole block.
    guarded: re.Pattern[str] = re.compile(
        r"^#ifdef ENABLE_OPENGL_CORE_PROFILE_RENDERER\n"
        r"((?:(?!#)[^\n]*\n)*?)"
        r"#endif\n",
        re.MULTILINE,
    )

    def unguard(match: re.Match[str]) -> str:
        body: str = match.group(1)
        # The body calls a gl_ or gfx_ function, e.g. "gfx_init(".
        assert re.search(r"\bg(l|fx)_\w+\(", body), body
        return body

    text = guarded.sub(unguard, text)
    text = rename_contract(text)
    # The GLuint type, as a whole word, becomes uint32_t.
    text = re.sub(r"\bGLuint\b", "uint32_t", text)
    text = replace_once(
        text,
        '#include "gl_render.h"\n',
        "",
    )
    text = replace_once(
        text,
        '#include "gui.h"\n\n#include "vulkan_render.h"\n',
        '#include "gfx.h"\n#include "gui.h"\n',
    )
    text = replace_once(
        text,
        "#ifdef ENABLE_VULKAN_RENDERER\n\n"
        "#define GLFW_INCLUDE_NONE\n"
        "#define GLFW_INCLUDE_VULKAN\n\n"
        "#include <GLFW/glfw3.h>\n\n"
        "#include <vulkan/vulkan.h>\n\n"
        "#else\n"
        "#include <GLFW/glfw3.h>\n"
        "#endif\n",
        "#define GLFW_INCLUDE_NONE\n#include <GLFW/glfw3.h>\n",
    )
    text = replace_once(
        text,
        "      // RENDER 3-D SCENE //\n\n      gfx_clear_color_buffer();",
        "      // RENDER 3-D SCENE //\n\n      gfx_begin_frame();\n"
        "      gfx_clear_color_buffer();",
    )
    text = replace_once(
        text,
        "      // SWAP AND POLL //\n      glfwSwapBuffers(g->window);\n",
        "      // SWAP AND POLL //\n      gfx_end_frame();\n",
    )
    text = replace_once(
        text,
        "    }\n\n    gui_cleanup();\n\n    // SHUTDOWN //\n",
        "    }\n\n    // SHUTDOWN //\n",
    )
    if "gfx_shutdown();" not in text:
        text = replace_once(
            text,
            "  glfwDestroyWindow(g->window);\n  glfwTerminate();\n",
            "  gui_cleanup();\n  gfx_shutdown();\n"
            "  glfwDestroyWindow(g->window);\n  glfwTerminate();\n",
        )
    text = replace_once(
        text,
        "    glfwMakeContextCurrent(g->window);\n    glfwSwapInterval(VSYNC);\n",
        "",
    )
    return text


def edit_gl_render(text: str) -> str:
    """Apply the gl_render.c half of the change.

    Args:
        text: gl_render.c's contents.

    Returns:
        The edited contents.
    """
    text = rename_contract(text)
    text = replace_once(text, '#include "gl_render.h"\n', '#include "gfx.h"\n')
    for helper in [
        "GLuint gl_make_shader(",
        "GLuint gl_load_shader(",
        "GLuint gl_make_program(",
        "GLuint gl_load_program(",
        "void gl_load_png_texture(",
        "int gl_graphics_loader_init(",
        "void gl_initiliaze_global_state(",
        "void gl_initiliaze_textures(",
    ]:
        # The helper's definition at the start of a line (escaped, so matched literally)
        # gets "static " in front of it.
        text = re.sub(
            "^" + re.escape(helper),
            "static " + helper,
            text,
            count=1,
            flags=re.MULTILINE,
        )
    for old, new in [
        (
            "void gfx_viewport(GLint x_min, GLint y_min, GLsizei x_width, "
            "GLsizei y_width) {",
            "void gfx_viewport(int x_min, int y_min, int x_width, int y_width) {",
        ),
        (
            "void gfx_scissor(GLint x_min, GLint y_min, GLsizei x_width, "
            "GLsizei y_height) {",
            "void gfx_scissor(int x_min, int y_min, int x_width, int y_height) {",
        ),
        (
            "GLuint gfx_gen_buffer(GLsizei size, const float* const data) {",
            "uint32_t gfx_gen_buffer(size_t size, const float* const data) {",
        ),
        (
            "  glBufferData(GL_ARRAY_BUFFER, size, data, GL_STATIC_DRAW);",
            "  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, data, "
            "GL_STATIC_DRAW);",
        ),
        (
            "void gfx_del_buffer(GLuint buffer) {",
            "void gfx_del_buffer(uint32_t buffer) {",
        ),
        (
            "GLuint gfx_gen_faces(int components, int faces, float* data) {\n"
            "  GLuint buffer = gfx_gen_buffer(\n"
            "      (GLsizei)(sizeof(float) * 6 * (size_t)components * "
            "(size_t)faces),\n"
            "      data);",
            "uint32_t gfx_gen_faces(int components, int faces, float* data) {\n"
            "  const uint32_t buffer = gfx_gen_buffer(\n"
            "      sizeof(float) * 6 * (size_t)components * (size_t)faces, data);",
        ),
        (
            "  gl_load_png_texture(TEXTURE_DIR \"sign.png\");\n}\n",
            "  gl_load_png_texture(TEXTURE_DIR \"sign.png\");\n}\n\n"
            "int gfx_init(void) {\n"
            "  glfwMakeContextCurrent(g->window);\n"
            "  glfwSwapInterval(VSYNC);\n"
            "  if (-1 == gl_graphics_loader_init()) {\n"
            "    return -1;\n"
            "  }\n"
            "  gl_initiliaze_global_state();\n"
            "  gl_initiliaze_textures();\n"
            "  return 0;\n"
            "}\n\n"
            "// The GL objects go with the context when main.c destroys the "
            "window.\n"
            "void gfx_shutdown(void) {}\n\n"
            "void gfx_begin_frame(void) {}\n\n"
            "void gfx_end_frame(void) { glfwSwapBuffers(g->window); }\n",
        ),
        (
            "void gfx_draw_triangles_3d_text(GLuint buffer",
            "void gfx_draw_triangles_3d_text(uint32_t buffer",
        ),
        (
            "void gfx_render_sky(GLuint buffer",
            "void gfx_render_sky(uint32_t buffer",
        ),
        (
            "void gfx_draw_lines(GLuint buffer",
            "void gfx_draw_lines(uint32_t buffer",
        ),
        (
            "void gfx_render_plant(GLuint plant_buffer)",
            "void gfx_render_plant(uint32_t plant_buffer)",
        ),
        (
            "void gfx_render_cube(GLuint cube_buffer)",
            "void gfx_render_cube(uint32_t cube_buffer)",
        ),
        (
            "void gfx_render_crosshairs(GLuint crosshair_buffer",
            "void gfx_render_crosshairs(uint32_t crosshair_buffer",
        ),
    ]:
        text = replace_once(text, old, new)
    return text


for name, edit in [("main.c", edit_main), ("gl_render.c", edit_gl_render)]:
    path: pathlib.Path = src / name
    path.write_text(edit(path.read_text()))
print("applied")
