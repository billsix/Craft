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

#include "config.h"

#ifdef ENABLE_OPENGL_CORE_PROFILE_RENDERER

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "GL/gl3w.h"

#include "tinycthread.h"
#include <GLFW/glfw3.h>

// N.B - this whitespace is required so that clang-format
// does not break the build.

#include "cube.h"
#include "lodepng.h"
#include "map.h"
#include "sign.h"
#include "util.h"

#include <stdbool.h>

#include "main.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"

// TEXTURE ids
uint32_t texture, font, sky, sign;

Block_Attributes block_attrib;
Line_Attributes line_attrib;
Text_Attributes text_attrib;
Sky_Attributes sky_attrib;

// A chunk vertex is 10 floats: position (3), normal (3), then uv (4: texture
// coordinates, with the ambient-occlusion and light values packed alongside).
enum {
  CHUNK_VERTEX_FLOATS = 10,
  CHUNK_NORMAL_OFFSET = 3,
  CHUNK_UV_OFFSET = 6,
  VERTICES_PER_FACE = 6
};

// The vertex array object every chunk draw uses. gl_initiliaze_global_state
// creates it and enables the chunk attributes on it once.
static GLuint chunk_vertex_array;

// textures/texture.png is an atlas of 16 by 16 tiles, each 16 by 16 texels.
// The block texture is a GL_TEXTURE_2D_ARRAY with one layer per tile, so a
// mip level never averages one tile into its neighbour; block_vertex.glsl
// turns an atlas coordinate into a layer and a coordinate in the tile.
enum {
  ATLAS_TILES_PER_ROW = 16,
  ATLAS_TILES = ATLAS_TILES_PER_ROW * ATLAS_TILES_PER_ROW,
  TILE_TEXELS = 16,
  TILE_MIP_LEVELS = 5  // 16, 8, 4, 2 and 1 texels square
};

// The block texture filtering in effect: -1 before the first frame, else the
// value of do_mipmapping it was last set for.
static int block_filter_mipmapped = -1;
static float max_anisotropy = 1.0f;

void gfx_viewport(int x_min, int y_min, int x_width, int y_width) {
  glViewport(x_min, y_min, x_width, y_width);
}

void gfx_clear_depth_buffer(void) { glClear(GL_DEPTH_BUFFER_BIT); }

void gfx_clear_color_buffer(void) { glClear(GL_COLOR_BUFFER_BIT); }

void gfx_enable_scissor_test(void) { glEnable(GL_SCISSOR_TEST); }

void gfx_disable_scissor_test(void) { glDisable(GL_SCISSOR_TEST); }

void gfx_scissor(int x_min, int y_min, int x_width, int y_height) {
  glScissor(x_min, y_min, x_width, y_height);
}

uint32_t gfx_gen_buffer(size_t size, const float* const data) {
  GLuint buffer;
  glGenBuffers(1, &buffer);
  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, data, GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  return buffer;
}

void gfx_del_buffer(uint32_t buffer) { glDeleteBuffers(1, &buffer); }

uint32_t gfx_gen_faces(int components, int faces, float* data) {
  const uint32_t buffer =
      gfx_gen_buffer(sizeof(float) * 6 * (size_t)components * (size_t)faces,
                     data);
  free(data);
  return buffer;
}

static GLuint gl_make_shader(GLenum type, const char* const source) {
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, NULL);
  glCompileShader(shader);

  int32_t status;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
  if (status == GL_FALSE) {
    int32_t length;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    char* const info = calloc_or_exit((size_t)length, sizeof(char));
    glGetShaderInfoLog(shader, length, NULL, info);
    fprintf(stderr, "glCompileShader failed:\n%s\n", info);
    free(info);
  }
  return shader;
}

static GLuint gl_load_shader(GLenum type, const char* const path) {
  char* const data = load_file(path);
  GLuint result = gl_make_shader(type, data);
  free(data);
  return result;
}

static GLuint gl_make_program(GLuint shader1, GLuint shader2) {
  GLuint program = glCreateProgram();
  glAttachShader(program, shader1);
  glAttachShader(program, shader2);
  glLinkProgram(program);
  GLint status;
  glGetProgramiv(program, GL_LINK_STATUS, &status);
  if (status == GL_FALSE) {
    int32_t length;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    char* const info = calloc_or_exit((size_t)length, sizeof(char));
    glGetProgramInfoLog(program, length, NULL, info);
    fprintf(stderr, "glLinkProgram failed: %s\n", info);
    free(info);
  }
  glDetachShader(program, shader1);
  glDetachShader(program, shader2);
  glDeleteShader(shader1);
  glDeleteShader(shader2);
  return program;
}

static GLuint gl_load_program(const char* path1, const char* path2) {
  GLuint shader1 = gl_load_shader(GL_VERTEX_SHADER, path1),
         shader2 = gl_load_shader(GL_FRAGMENT_SHADER, path2),
         program = gl_make_program(shader1, shader2);
  return program;
}

// Decodes a PNG to RGBA rows ordered bottom-up, as OpenGL expects; exits on
// failure. The caller frees the result.
static unsigned char* gl_decode_png(const char* const file_name,
                                    unsigned int* width,
                                    unsigned int* height) {
  unsigned char* data;
  const unsigned int error =
      lodepng_decode32_file(&data, width, height, file_name);
  if (error) {
    fprintf(stderr,
            "load_png_texture %s failed, error %u: %s\n",
            file_name,
            error,
            lodepng_error_text(error));
    exit(1);
  }
  flip_image_vertical(data, *width, *height);
  return data;
}

static void gl_load_png_texture(const char* const file_name) {
  unsigned int width, height;
  unsigned char* const data = gl_decode_png(file_name, &width, &height);
  glTexImage2D(GL_TEXTURE_2D,
               0,
               GL_RGBA,
               (GLsizei)width,
               (GLsizei)height,
               0,
               GL_RGBA,
               GL_UNSIGNED_BYTE,
               data);
  free(data);
}

// Writes the next mip level of one tile: each texel is a 2 by 2 block of
// source (size texels square, RGBA) averaged with every colour weighted by
// its alpha, so a transparent texel lends the result none of its colour.
static void downsample_tile(const unsigned char* const source,
                            unsigned int size,
                            unsigned char* const destination) {
  const unsigned int half = size / 2;
  for (unsigned int y = 0; y < half; y++) {
    for (unsigned int x = 0; x < half; x++) {
      unsigned int weighted[3] = {0, 0, 0};
      unsigned int alpha = 0;
      for (unsigned int dy = 0; dy < 2; dy++) {
        for (unsigned int dx = 0; dx < 2; dx++) {
          const unsigned char* const texel =
              source + ((2 * y + dy) * size + 2 * x + dx) * 4;
          alpha += texel[3];
          for (unsigned int c = 0; c < 3; c++) {
            weighted[c] += texel[c] * (unsigned int)texel[3];
          }
        }
      }
      unsigned char* const out = destination + (y * half + x) * 4;
      for (unsigned int c = 0; c < 3; c++) {
        out[c] = alpha ? (unsigned char)((weighted[c] + alpha / 2) / alpha) : 0;
      }
      out[3] = (unsigned char)((alpha + 2) / 4);
    }
  }
}

// Gives each transparent texel of a tile (size texels square, RGBA) the
// average colour of its coloured 4-neighbours, spreading outward until every
// transparent texel has one. Linear filtering next to a hole then blends in
// the colour around the hole instead of black. Alpha is unchanged.
static void bleed_tile_colors(unsigned char* const tile, unsigned int size) {
  bool colored[TILE_TEXELS * TILE_TEXELS];
  for (unsigned int i = 0; i < size * size; i++) {
    colored[i] = tile[i * 4 + 3] > 0;
  }
  bool changed = true;
  while (changed) {
    changed = false;
    bool next_colored[TILE_TEXELS * TILE_TEXELS];
    memcpy(next_colored, colored, sizeof(bool) * size * size);
    for (unsigned int y = 0; y < size; y++) {
      for (unsigned int x = 0; x < size; x++) {
        if (colored[y * size + x]) {
          continue;
        }
        const int neighbours[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        unsigned int sum[3] = {0, 0, 0};
        unsigned int count = 0;
        for (int n = 0; n < 4; n++) {
          const int nx = (int)x + neighbours[n][0];
          const int ny = (int)y + neighbours[n][1];
          if (nx < 0 || ny < 0 || nx >= (int)size || ny >= (int)size ||
              !colored[(unsigned int)ny * size + (unsigned int)nx]) {
            continue;
          }
          const unsigned char* const texel =
              tile + ((unsigned int)ny * size + (unsigned int)nx) * 4;
          for (unsigned int c = 0; c < 3; c++) {
            sum[c] += texel[c];
          }
          count++;
        }
        if (count) {
          for (unsigned int c = 0; c < 3; c++) {
            tile[(y * size + x) * 4 + c] =
                (unsigned char)((sum[c] + count / 2) / count);
          }
          next_colored[y * size + x] = true;
          changed = true;
        }
      }
    }
    memcpy(colored, next_colored, sizeof(bool) * size * size);
  }
}

// Loads the block atlas into the bound GL_TEXTURE_2D_ARRAY, one layer per
// tile with every mip level. The atlas marks a hole with exact magenta
// (255, 0, 255); those texels become transparent first, so no mip level
// blends the magenta into a visible colour, and block_fragment.glsl
// discards on alpha.
static void gl_load_block_texture_array(const char* const file_name) {
  unsigned int width, height;
  unsigned char* const atlas = gl_decode_png(file_name, &width, &height);
  if (width != ATLAS_TILES_PER_ROW * TILE_TEXELS || width != height) {
    fprintf(stderr,
            "%s is %ux%u; the block atlas must be %dx%d\n",
            file_name,
            width,
            height,
            ATLAS_TILES_PER_ROW * TILE_TEXELS,
            ATLAS_TILES_PER_ROW * TILE_TEXELS);
    exit(1);
  }
  for (unsigned int i = 0; i < width * height; i++) {
    unsigned char* const texel = atlas + i * 4;
    if (texel[0] == 255 && texel[1] == 0 && texel[2] == 255) {
      texel[0] = texel[1] = texel[2] = texel[3] = 0;
    }
  }
  const size_t tile_bytes = TILE_TEXELS * TILE_TEXELS * 4;
  unsigned char* level = malloc_or_exit(tile_bytes * ATLAS_TILES);
  unsigned char* next = malloc_or_exit(tile_bytes * ATLAS_TILES / 4);
  // Layer l is the tile in column l % 16 and row l / 16, counting rows from
  // the bottom of the (already flipped) atlas, as the shader's coordinates do.
  for (unsigned int layer = 0; layer < ATLAS_TILES; layer++) {
    const unsigned int column = layer % ATLAS_TILES_PER_ROW;
    const unsigned int row = layer / ATLAS_TILES_PER_ROW;
    for (unsigned int y = 0; y < TILE_TEXELS; y++) {
      memcpy(
          level + layer * tile_bytes + y * TILE_TEXELS * 4,
          atlas + ((row * TILE_TEXELS + y) * width + column * TILE_TEXELS) * 4,
          TILE_TEXELS * 4);
    }
  }
  free(atlas);
  unsigned int size = TILE_TEXELS;
  for (int mip = 0; mip < TILE_MIP_LEVELS; mip++) {
    for (unsigned int layer = 0; layer < ATLAS_TILES; layer++) {
      bleed_tile_colors(level + layer * size * size * 4, size);
    }
    glTexImage3D(GL_TEXTURE_2D_ARRAY,
                 mip,
                 GL_RGBA8,
                 (GLsizei)size,
                 (GLsizei)size,
                 ATLAS_TILES,
                 0,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 level);
    if (size > 1) {
      for (unsigned int layer = 0; layer < ATLAS_TILES; layer++) {
        downsample_tile(level + layer * size * size * 4,
                        size,
                        next + layer * (size / 2) * (size / 2) * 4);
      }
      unsigned char* const done = level;
      level = next;
      next = done;
      size /= 2;
    }
  }
  free(level);
  free(next);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, 0);
  glTexParameteri(GL_TEXTURE_2D_ARRAY,
                  GL_TEXTURE_MAX_LEVEL,
                  TILE_MIP_LEVELS - 1);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

// Sets the block texture's minification filter for do_mipmapping: trilinear
// and anisotropic when on, else the nearest texel of level 0. Magnification
// stays nearest either way, so blocks near the camera keep their hard pixel
// edges. Expects the block texture bound.
static void gl_apply_block_filter(void) {
  if (block_filter_mipmapped == (int)do_mipmapping) {
    return;
  }
  block_filter_mipmapped = (int)do_mipmapping;
  glTexParameteri(GL_TEXTURE_2D_ARRAY,
                  GL_TEXTURE_MIN_FILTER,
                  do_mipmapping ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
  if (max_anisotropy > 1.0f) {
    glTexParameterf(GL_TEXTURE_2D_ARRAY,
                    GL_TEXTURE_MAX_ANISOTROPY,
                    do_mipmapping ? max_anisotropy : 1.0f);
  }
}

void GLAPIENTRY GLMessageCallback(GLenum source,
                                  GLenum type,
                                  GLuint id,
                                  GLenum severity,
                                  GLsizei length,
                                  const GLchar* message,
                                  const void* userParam) {
  // source, id, length and userParam are fixed by the GLDEBUGPROC signature.
  (void)source;
  (void)id;
  (void)length;
  (void)userParam;
  char severity_name[100];
  memset(&severity_name, 0, sizeof(char) * sizeof(severity_name));
  switch (severity) {
    case GL_DEBUG_SEVERITY_HIGH: {
      const char name[] = "SEVERITY HIGH";
      strncpy(severity_name, name, strlen(name));
      break;
    }
    case GL_DEBUG_SEVERITY_MEDIUM: {
      const char name[] = "SEVERITY MED";
      strncpy(severity_name, name, strlen(name));
      break;
    }
    case GL_DEBUG_SEVERITY_LOW: {
      const char name[] = "SEVERITY LOW";
      strncpy(severity_name, name, strlen(name));
      break;
    }
    case GL_DEBUG_SEVERITY_NOTIFICATION: {
      const char name[] = "SEVERITY NOTIFICATION";
      strncpy(severity_name, name, strlen(name));
      break;
    }
  }
  fprintf(stderr,
          "GL CALLBACK: %s type = 0x%x, severity = %s, message = %s\n",
          (type == GL_DEBUG_TYPE_ERROR ? "** GL ERROR **" : ""),
          type,
          severity_name,
          message);
}

static int gl_graphics_loader_init(void) {
  int return_code = -1;  // error
  if (gl3wInit()) {
    goto exit;
  }
  printf("OpenGL %s, GLSL %s\n",
         glGetString(GL_VERSION),
         glGetString(GL_SHADING_LANGUAGE_VERSION));
  if (gl3wIsSupported(3, 3)) {
    fprintf(stderr, "OpenGL 3.3 is supported\n");
    return_code = 0;
  }
  if (gl3wIsSupported(4, 3)) {
    fprintf(stderr, "OpenGL 4.3 is supported\n");

#if NDEBUG
#else
    glEnable(GL_DEBUG_OUTPUT);
    glDebugMessageCallback(GLMessageCallback, 0);
#endif
    return_code = 0;
  }

exit:
  return return_code;
}

static void gl_initiliaze_global_state(void) {
  glEnable(GL_CULL_FACE);
  glEnable(GL_DEPTH_TEST);
  glLogicOp(GL_INVERT);
  glClearColor(0, 0, 0, 1);

#define SHADER_DIR RESOURCE_PATH "/shaders/"

  GLuint program = gl_load_program(SHADER_DIR "block_vertex.glsl",
                                   SHADER_DIR "block_fragment.glsl");
  // initiliaze shaders
  block_attrib = (Block_Attributes){
      .program = program,
      .position = (GLuint)glGetAttribLocation(program, "position"),
      .normal = (GLuint)glGetAttribLocation(program, "normal"),
      .uv = (GLuint)glGetAttribLocation(program, "uv"),
      .matrix = glGetUniformLocation(program, "matrix"),
      .sampler = glGetUniformLocation(program, "sampler"),
      .camera = glGetUniformLocation(program, "camera"),
      .timer = glGetUniformLocation(program, "timer"),
      .sky_sampler = glGetUniformLocation(program, "sky_sampler"),
      .daylight = glGetUniformLocation(program, "daylight"),
      .fog_distance = glGetUniformLocation(program, "fog_distance"),
      .ortho = glGetUniformLocation(program, "ortho"),
      .enable_ambient_occlusion =
          glGetUniformLocation(program, "enable_ambient_occlusion")};

  program = gl_load_program(SHADER_DIR "line_vertex.glsl",
                            SHADER_DIR "line_fragment.glsl");
  line_attrib = (Line_Attributes){
      .program = program,
      .position = (GLuint)glGetAttribLocation(program, "position"),
      .matrix = glGetUniformLocation(program, "matrix")};

  program = gl_load_program(SHADER_DIR "text_vertex.glsl",
                            SHADER_DIR "text_fragment.glsl");
  text_attrib = (Text_Attributes){
      .program = program,
      .position = (GLuint)glGetAttribLocation(program, "position"),
      .uv = (GLuint)glGetAttribLocation(program, "uv"),
      .matrix = glGetUniformLocation(program, "matrix"),
      .sampler = glGetUniformLocation(program, "sampler"),
      .is_sign = glGetUniformLocation(program, "is_sign")};

  program = gl_load_program(SHADER_DIR "sky_vertex.glsl",
                            SHADER_DIR "sky_fragment.glsl");
  sky_attrib = (Sky_Attributes){
      .program = program,
      .position = (GLuint)glGetAttribLocation(program, "position"),
      .normal = (GLuint)glGetAttribLocation(program, "normal"),
      .uv = (GLuint)glGetAttribLocation(program, "uv"),
      .matrix = glGetUniformLocation(program, "matrix"),
      .sampler = glGetUniformLocation(program, "sampler"),
      .timer = glGetUniformLocation(program, "timer")};

  glGenVertexArrays(1, &chunk_vertex_array);
  glBindVertexArray(chunk_vertex_array);
  glEnableVertexAttribArray(block_attrib.position);
  glEnableVertexAttribArray(block_attrib.normal);
  glEnableVertexAttribArray(block_attrib.uv);
  glBindVertexArray(0);
}

static void gl_initiliaze_textures(void) {
#define TEXTURE_DIR RESOURCE_PATH "/textures/"
  glActiveTexture(GL_TEXTURE0);
  // LOAD TEXTURES //
  if (gl3wIsSupported(4, 6)) {
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &max_anisotropy);
    max_anisotropy = MIN_NUMBER(max_anisotropy, 16.0f);
  }
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl_load_block_texture_array(TEXTURE_DIR "texture.png");

  glGenTextures(1, &font);
  glBindTexture(GL_TEXTURE_2D, font);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  gl_load_png_texture(TEXTURE_DIR "font.png");

  glGenTextures(1, &sky);
  glBindTexture(GL_TEXTURE_2D, sky);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  gl_load_png_texture(TEXTURE_DIR "sky.png");

  glGenTextures(1, &sign);
  glBindTexture(GL_TEXTURE_2D, sign);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  gl_load_png_texture(TEXTURE_DIR "sign.png");
}

int gfx_init(void) {
  glfwMakeContextCurrent(g->window);
  glfwSwapInterval(VSYNC);
  if (-1 == gl_graphics_loader_init()) {
    return -1;
  }
  gl_initiliaze_global_state();
  gl_initiliaze_textures();
  return 0;
}

// The GL objects go with the context when main.c destroys the window.
void gfx_shutdown(void) {}

void gfx_begin_frame(void) {}

void gfx_end_frame(void) { glfwSwapBuffers(g->window); }

void gfx_setup_render_chunks(
    const float* const matrix,
    const PositionAndOrientation* const positionAndOrientation,
    float light) {
  glUseProgram(block_attrib.program);
  glUniformMatrix4fv(block_attrib.matrix, 1, GL_FALSE, matrix);
  glUniform3f(block_attrib.camera,
              positionAndOrientation->x,
              positionAndOrientation->y,
              positionAndOrientation->z);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl_apply_block_filter();
  glUniform1i(block_attrib.sampler, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, sky);
  glUniform1i(block_attrib.sky_sampler, 1);
  glUniform1f(block_attrib.daylight, light);
  glUniform1f(block_attrib.fog_distance, (float)g->render_radius * CHUNK_SIZE);
  glUniform1i(block_attrib.ortho, g->ortho);
  glUniform1i(block_attrib.enable_ambient_occlusion, enable_ambient_occlusion);
  glUniform1f(block_attrib.timer, time_of_day());
}

void gfx_render_chunk(const Chunk* const chunk) {
  // Each attribute pointer records the buffer bound when it is set, so the
  // pointers are set per chunk while the vertex array itself is reused.
  const GLsizei stride = sizeof(float) * CHUNK_VERTEX_FLOATS;
  glBindVertexArray(chunk_vertex_array);
  glBindBuffer(GL_ARRAY_BUFFER, chunk->buffer);
  glVertexAttribPointer(block_attrib.position,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        stride,
                        0);
  glVertexAttribPointer(block_attrib.normal,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        stride,
                        (GLvoid*)(sizeof(float) * CHUNK_NORMAL_OFFSET));
  glVertexAttribPointer(block_attrib.uv,
                        4,
                        GL_FLOAT,
                        GL_FALSE,
                        stride,
                        (GLvoid*)(sizeof(float) * CHUNK_UV_OFFSET));
  glDrawArrays(GL_TRIANGLES, 0, chunk->faces * VERTICES_PER_FACE);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindVertexArray(0);
}

void gfx_draw_triangles_3d_text(uint32_t buffer, int count) {
  GLuint vertexArrayID;
  glGenVertexArrays(1, &vertexArrayID);
  glBindVertexArray(vertexArrayID);

  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glEnableVertexAttribArray(text_attrib.position);
  glEnableVertexAttribArray(text_attrib.uv);
  glVertexAttribPointer(text_attrib.position,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 5,
                        0);
  glVertexAttribPointer(text_attrib.uv,
                        2,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 5,
                        (GLvoid*)(sizeof(float) * 3));
  glDrawArrays(GL_TRIANGLES, 0, count);
  glDisableVertexAttribArray(text_attrib.position);
  glDisableVertexAttribArray(text_attrib.uv);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  glDeleteVertexArrays(1, &vertexArrayID);
}

void gfx_setup_render_signs(const float* const matrix) {
  glUseProgram(text_attrib.program);
  glUniformMatrix4fv(text_attrib.matrix, 1, GL_FALSE, matrix);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, sign);
  glUniform1i(text_attrib.sampler, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, font);
  glUniform1i(text_attrib.is_sign, 1);
}

void gfx_render_signs(const Chunk* const chunk) {
  // draw signs
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(-8, -1024);
  // TODO
  //  figure out why sign_buffer can ever
  //  be 0
  if (chunk->sign_buffer != 0) {
    gfx_draw_triangles_3d_text(chunk->sign_buffer, chunk->sign_faces * 6);
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
}

void gfx_render_sign(const float* const matrix, int x, int y, int z, int face) {
  glUseProgram(text_attrib.program);
  glUniformMatrix4fv(text_attrib.matrix, 1, GL_FALSE, matrix);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, sign);
  glUniform1i(text_attrib.sampler, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, font);
  glUniform1i(text_attrib.is_sign, 1);
  char text[MAX_SIGN_LENGTH];
  strncpy(text, g->typing_buffer + 1, MAX_SIGN_LENGTH);
  text[MAX_SIGN_LENGTH - 1] = '\0';
  float* const data = malloc_faces(5, (int)strlen(text));
  int length = _gen_sign_buffer(data, (float)x, (float)y, (float)z, face, text);
  GLuint buffer = gfx_gen_faces(5, length, data);

  // draw sign
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(-8, -1024);
  gfx_draw_triangles_3d_text(buffer, length * 6);
  glDisable(GL_POLYGON_OFFSET_FILL);

  gfx_del_buffer(buffer);
}

void gfx_setup_render_players(
    const float* const matrix,
    const PositionAndOrientation* const positionAndOrientation) {
  glUseProgram(block_attrib.program);
  glUniformMatrix4fv(block_attrib.matrix, 1, GL_FALSE, matrix);
  glUniform3f(block_attrib.camera,
              positionAndOrientation->x,
              positionAndOrientation->y,
              positionAndOrientation->z);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl_apply_block_filter();
  glUniform1i(block_attrib.sampler, 0);
  glUniform1i(block_attrib.enable_ambient_occlusion, enable_ambient_occlusion);
  glUniform1f(block_attrib.timer, time_of_day());
}

void gfx_render_player(const Player* const other_player) {
  // TODO -
  // make and initilize the VAO once at initilization time.
  // only thing that should happen here
  // is 1) binding the vao, 2) binding the vbo,
  // 3) setting the vertexattribpointers
  // 4) draw arrays 5) cleanup
  // also, remove magic numbers, like 36

  // draw player
  GLuint vertexArrayID;
  glGenVertexArrays(1, &vertexArrayID);
  glBindVertexArray(vertexArrayID);
  glBindBuffer(GL_ARRAY_BUFFER, other_player->buffer);
  glEnableVertexAttribArray(block_attrib.position);
  glEnableVertexAttribArray(block_attrib.normal);
  glEnableVertexAttribArray(block_attrib.uv);
  glVertexAttribPointer(block_attrib.position,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        0);
  glVertexAttribPointer(block_attrib.normal,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        (GLvoid*)(sizeof(float) * 3));
  glVertexAttribPointer(block_attrib.uv,
                        4,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        (GLvoid*)(sizeof(float) * 6));
  glDrawArrays(GL_TRIANGLES, 0, 36);
  glDisableVertexAttribArray(block_attrib.position);
  glDisableVertexAttribArray(block_attrib.normal);
  glDisableVertexAttribArray(block_attrib.uv);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glDeleteVertexArrays(1, &vertexArrayID);
}

void gfx_render_sky(uint32_t buffer, const float* const matrix) {
  glUseProgram(sky_attrib.program);
  glUniformMatrix4fv(sky_attrib.matrix, 1, GL_FALSE, matrix);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, sky);
  glUniform1i(sky_attrib.sampler, 0);
  glUniform1f(sky_attrib.timer, time_of_day());

  // draw sky
  // make and initilize the VAO once at initilization time.
  // only thing that should happen here
  // is 1) binding the vao, 2) binding the vbo,
  // 3) setting the vertexattribpointers
  // 4) draw arrays 5) cleanup
  // TODO - remove magic numbers, like 512 * 3

  GLuint vertexArrayID;
  glGenVertexArrays(1, &vertexArrayID);
  glBindVertexArray(vertexArrayID);

  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glEnableVertexAttribArray(sky_attrib.position);
  // TODO
  // Figure out why I have to do this check.
  // If I don't, I will get an OpenGL error
  if ((int)sky_attrib.normal >= 0) {
    glEnableVertexAttribArray(sky_attrib.normal);
  }
  glEnableVertexAttribArray(sky_attrib.uv);
  glVertexAttribPointer(sky_attrib.position,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 8,
                        0);
  // TODO
  // Figure out why I have to do this check.
  // If I don't, I will get an OpenGL error
  if ((int)sky_attrib.normal >= 0) {
    glVertexAttribPointer(sky_attrib.normal,
                          3,
                          GL_FLOAT,
                          GL_FALSE,
                          sizeof(float) * 8,
                          (GLvoid*)(sizeof(float) * 3));
  }
  glVertexAttribPointer(sky_attrib.uv,
                        2,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 8,
                        (GLvoid*)(sizeof(float) * 6));
  glDrawArrays(GL_TRIANGLES, 0, 512 * 3);
  glDisableVertexAttribArray(sky_attrib.position);
  // TODO
  // Figure out why I have to do this check.
  // If I don't, I will get an OpenGL error
  if ((int)sky_attrib.normal >= 0) {
    glDisableVertexAttribArray(sky_attrib.normal);
  }
  glDisableVertexAttribArray(sky_attrib.uv);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  glDeleteVertexArrays(1, &vertexArrayID);
}

void gfx_draw_lines(uint32_t buffer, int components, int count) {
  GLuint vertexArrayID;
  glGenVertexArrays(1, &vertexArrayID);
  glBindVertexArray(vertexArrayID);

  glBindBuffer(GL_ARRAY_BUFFER, buffer);
  glEnableVertexAttribArray(line_attrib.position);
  glVertexAttribPointer(line_attrib.position,
                        components,
                        GL_FLOAT,
                        GL_FALSE,
                        0,
                        0);
  glDrawArrays(GL_LINES, 0, count);
  glDisableVertexAttribArray(line_attrib.position);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  glDeleteVertexArrays(1, &vertexArrayID);
}

void gfx_render_wireframe(const float* const matrix, int hx, int hy, int hz) {
  glUseProgram(line_attrib.program);
  glLineWidth(1);
  glEnable(GL_COLOR_LOGIC_OP);
  glUniformMatrix4fv(line_attrib.matrix, 1, GL_FALSE, matrix);
  GLuint wireframe_buffer;
  {
    // initilize wireframe_buffer
    float data[72];
    make_cube_wireframe(data, (float)hx, (float)hy, (float)hz, (float)0.53);
    wireframe_buffer = gfx_gen_buffer(sizeof(data), data);
  }
  gfx_draw_lines(wireframe_buffer, 3, 24);
  gfx_del_buffer(wireframe_buffer);
  glDisable(GL_COLOR_LOGIC_OP);
}

void gfx_render_text(const float* const matrix,
                     int justify,
                     float x,
                     float y,
                     float n,
                     const char* const text) {
  glUseProgram(text_attrib.program);
  glUniformMatrix4fv(text_attrib.matrix, 1, GL_FALSE, matrix);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, font);
  glUniform1i(text_attrib.sampler, 0);
  // extra1 = is_sign
  glUniform1i(text_attrib.is_sign, 0);
  const int length = (int)strlen(text);
  x -= n * justify * (length - 1) / 2;
  GLuint text_buffer;
  {
    // initialize text_buffer
    float* const data = malloc_faces(4, length);
    for (int i = 0; i < length; i++) {
      make_character(data + i * 24, x, y, n / 2, n, text[i]);
      x += n;
    }
    text_buffer = gfx_gen_faces(4, length, data);
  }
  // draw text
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  GLuint vertexArrayID;
  glGenVertexArrays(1, &vertexArrayID);
  glBindVertexArray(vertexArrayID);

  glBindBuffer(GL_ARRAY_BUFFER, text_buffer);
  glEnableVertexAttribArray(text_attrib.position);
  glEnableVertexAttribArray(text_attrib.uv);
  glVertexAttribPointer(text_attrib.position,
                        2,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 4,
                        0);
  glVertexAttribPointer(text_attrib.uv,
                        2,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 4,
                        (GLvoid*)(sizeof(float) * 2));
  glDrawArrays(GL_TRIANGLES, 0, length * 6);
  glDisableVertexAttribArray(text_attrib.position);
  glDisableVertexAttribArray(text_attrib.uv);
  glBindBuffer(GL_ARRAY_BUFFER, 0);

  glDeleteVertexArrays(1, &vertexArrayID);

  glDisable(GL_BLEND);

  gfx_del_buffer(text_buffer);
}

void gfx_render_item(const float* const matrix) {
  glUseProgram(block_attrib.program);
  glUniformMatrix4fv(block_attrib.matrix, 1, GL_FALSE, matrix);
  glUniform3f(block_attrib.camera, 0, 0, 5);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
  gl_apply_block_filter();
  glUniform1i(block_attrib.sampler, 0);
  glUniform1i(block_attrib.enable_ambient_occlusion, enable_ambient_occlusion);
  glUniform1f(block_attrib.timer, time_of_day());
}

void gfx_render_plant(uint32_t plant_buffer) {
  GLuint vertexArrayID;
  glGenVertexArrays(1, &vertexArrayID);
  glBindVertexArray(vertexArrayID);
  glBindBuffer(GL_ARRAY_BUFFER, plant_buffer);
  glEnableVertexAttribArray(block_attrib.position);
  glEnableVertexAttribArray(block_attrib.normal);
  glEnableVertexAttribArray(block_attrib.uv);
  glVertexAttribPointer(block_attrib.position,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        0);
  glVertexAttribPointer(block_attrib.normal,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        (GLvoid*)(sizeof(float) * 3));
  glVertexAttribPointer(block_attrib.uv,
                        4,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        (GLvoid*)(sizeof(float) * 6));
  glDrawArrays(GL_TRIANGLES, 0, 24);
  glDisableVertexAttribArray(block_attrib.position);
  glDisableVertexAttribArray(block_attrib.normal);
  glDisableVertexAttribArray(block_attrib.uv);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glDeleteVertexArrays(1, &vertexArrayID);
}

void gfx_render_cube(uint32_t cube_buffer) {
  // TODO -
  // make and initilize the VAO once at initilization time.
  // only thing that should happen here
  // is 1) binding the vao, 2) binding the vbo,
  // 3) setting the vertexattribpointers
  // 4) draw arrays 5) cleanup
  // also, remove magic numbers, like 36

  GLuint vertexArrayID;
  glGenVertexArrays(1, &vertexArrayID);
  glBindVertexArray(vertexArrayID);
  glBindBuffer(GL_ARRAY_BUFFER, cube_buffer);
  glEnableVertexAttribArray(block_attrib.position);
  glEnableVertexAttribArray(block_attrib.normal);
  glEnableVertexAttribArray(block_attrib.uv);
  glVertexAttribPointer(block_attrib.position,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        0);
  glVertexAttribPointer(block_attrib.normal,
                        3,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        (GLvoid*)(sizeof(float) * 3));
  glVertexAttribPointer(block_attrib.uv,
                        4,
                        GL_FLOAT,
                        GL_FALSE,
                        sizeof(float) * 10,
                        (GLvoid*)(sizeof(float) * 6));
  glDrawArrays(GL_TRIANGLES, 0, 36);
  glDisableVertexAttribArray(block_attrib.position);
  glDisableVertexAttribArray(block_attrib.normal);
  glDisableVertexAttribArray(block_attrib.uv);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glDeleteVertexArrays(1, &vertexArrayID);
}

void gfx_render_crosshairs(uint32_t crosshair_buffer,
                           const float* const matrix) {
  glUseProgram(line_attrib.program);
  // TODO -
  //  do something with this, remove it, etc
  //  commented out because in core profile,
  //  a linewidth greater than 1.0 results
  //  in an invalid value error
  // glLineWidth(4.0 * ((float)g->scale));
  glEnable(GL_COLOR_LOGIC_OP);
  glUniformMatrix4fv(line_attrib.matrix, 1, GL_FALSE, matrix);

  gfx_draw_lines(crosshair_buffer, 2, 4);
  glDisable(GL_COLOR_LOGIC_OP);
}

#endif
