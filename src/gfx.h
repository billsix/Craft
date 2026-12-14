/*
 * Copyright (C) 2013 Michael Fogleman
 *               2020 William Emerison Six
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

// The graphics backend contract. main.c draws only through these functions,
// and the build links exactly one backend that defines them: gl_render.c
// (OpenGL 3.3 core) or vulkan_render.c. Buffers are opaque handles; 0 is
// none. Coordinates in gfx_viewport and gfx_scissor are in pixels from the
// bottom-left corner of the window, as in OpenGL.

#ifndef _gfx_h_
#define _gfx_h_

#include <stddef.h>
#include <stdint.h>

// Include after main.h, which defines Chunk, Player and PositionAndOrientation.

// Set up the backend for g->window, which main.c has created with the
// window hints the backend needs. Returns 0 on success, -1 on failure.
int gfx_init(void);
void gfx_shutdown(void);

// Bracket the drawing of one frame; gfx_end_frame presents it.
void gfx_begin_frame(void);
void gfx_end_frame(void);

void gfx_viewport(int x, int y, int width, int height);
void gfx_clear_depth_buffer(void);
void gfx_clear_color_buffer(void);
void gfx_enable_scissor_test(void);
void gfx_disable_scissor_test(void);
void gfx_scissor(int x, int y, int width, int height);

uint32_t gfx_gen_buffer(size_t size, const float* const data);
void gfx_del_buffer(uint32_t buffer);
// Uploads faces * 6 vertices of components floats each, then frees data.
uint32_t gfx_gen_faces(int components, int faces, float* data);

void gfx_setup_render_chunks(
    const float* matrix,
    const PositionAndOrientation* const positionAndOrientation,
    float light);
void gfx_render_chunk(const Chunk* const chunk);
void gfx_draw_triangles_3d_text(uint32_t buffer, int count);
void gfx_setup_render_signs(const float* const matrix);
void gfx_render_signs(const Chunk* const chunk);
void gfx_render_sign(const float* const matrix, int x, int y, int z, int face);
void gfx_setup_render_players(
    const float* const matrix,
    const PositionAndOrientation* const positionAndOrientation);
void gfx_render_player(const Player* const other_player);
void gfx_render_sky(uint32_t buffer, const float* const matrix);
void gfx_draw_lines(uint32_t buffer, int components, int count);
void gfx_render_wireframe(const float* const matrix, int hx, int hy, int hz);
void gfx_render_text(const float* const matrix,
                     int justify,
                     float x,
                     float y,
                     float n,
                     const char* const text);
void gfx_render_item(const float* const matrix);
void gfx_render_plant(uint32_t plant_buffer);
void gfx_render_cube(uint32_t cube_buffer);
void gfx_render_crosshairs(uint32_t crosshair_buffer,
                           const float* const matrix);

#endif
