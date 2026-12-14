/*
 * Copyright (C) 2026 William Emerison Six
 *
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

#include "block_texture.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lodepng.h"
#include "util.h"

unsigned char* decode_png_bottom_up(const char* const file_name,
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

void build_block_texture(const char* const file_name,
                         Block_Mip_Level emit,
                         void* user) {
  unsigned int width, height;
  unsigned char* const atlas = decode_png_bottom_up(file_name, &width, &height);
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
    emit(mip, size, level, user);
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
}
