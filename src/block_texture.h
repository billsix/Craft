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

// The block texture's pixels, built on the CPU for every graphics backend.
// textures/texture.png is an atlas of 16 by 16 tiles, each 16 by 16 texels.
// The block texture is an array with one layer per tile, so a mip level never
// averages one tile into its neighbour; block_vertex.glsl turns an atlas
// coordinate into a layer and a coordinate in the tile.

#ifndef _block_texture_h_
#define _block_texture_h_

// The directory of textures/, from config.h's RESOURCE_PATH.
#define TEXTURE_DIR RESOURCE_PATH "/textures/"

enum {
  ATLAS_TILES_PER_ROW = 16,
  ATLAS_TILES = ATLAS_TILES_PER_ROW * ATLAS_TILES_PER_ROW,
  TILE_TEXELS = 16,
  TILE_MIP_LEVELS = 5  // 16, 8, 4, 2 and 1 texels square
};

// Decodes a PNG to RGBA rows ordered bottom-up, the order texture coordinates
// count rows in; exits on failure. The caller frees the result.
unsigned char* decode_png_bottom_up(const char* const file_name,
                                    unsigned int* width,
                                    unsigned int* height);

// Receives one mip level of the block texture: every layer, size texels
// square, RGBA, layer after layer. The pixels are valid only during the call.
typedef void (*Block_Mip_Level)(int mip,
                                unsigned int size,
                                const unsigned char* const layers,
                                void* user);

// Builds the block texture from the atlas file_name and hands each mip level,
// from 0 (TILE_TEXELS square) to TILE_MIP_LEVELS - 1, to emit. The atlas marks
// a hole with exact magenta (255, 0, 255); those texels become transparent
// first, so no mip level blends the magenta into a visible colour, and
// block_fragment.glsl discards on alpha. Exits if the atlas has the wrong size.
void build_block_texture(const char* const file_name,
                         Block_Mip_Level emit,
                         void* user);

#endif
