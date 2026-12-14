/*
 * Copyright (C) 2020 William Emerison Six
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

// What the Vulkan backend shares with gui-vulkan.cpp, which draws the Dear
// ImGui overlay into the backend's render pass. main.c uses gfx.h only.

#ifndef _vulkan_render_h_
#define _vulkan_render_h_

#include <stdint.h>

#include <vulkan/vulkan.h>

#include "util.h"

BEGIN_C_DECL

typedef struct {
  VkInstance instance;
  VkPhysicalDevice physical_device;
  VkDevice device;
  uint32_t queue_family;
  VkQueue queue;
  VkRenderPass render_pass;
  uint32_t min_image_count;
  uint32_t image_count;
} Vulkan_Context;

// Valid from gfx_init until gfx_shutdown.
const Vulkan_Context* vulkan_context(void);

// The command buffer of the frame being recorded, inside the render pass;
// VK_NULL_HANDLE between gfx_end_frame and the next gfx_begin_frame, and for a
// frame that is skipped (a minimized window).
VkCommandBuffer vulkan_frame_command_buffer(void);

// Exits with a message when result is an error.
void vulkan_check(VkResult result);

END_C_DECL

#endif
