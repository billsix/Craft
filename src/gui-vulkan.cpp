/*
 * Copyright (C) 2020 William Emerison Six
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

/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2014-2020 Omar Cornut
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

// The Dear ImGui overlay for the Vulkan backend. vulkan_render.c owns the
// device, swapchain and render pass; this file records ImGui into the frame
// the backend is recording.

#include <stdbool.h>
#include <stdint.h>

#define GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_vulkan.h"

#include "config.h"

#include "tinycthread.h"

#include "sign.h"

#include "map.h"

#include "main.h"

#include "gui.h"
#include "vulkan_render.h"

void gui_init() {
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();

  const Vulkan_Context* const context = vulkan_context();
  ImGui_ImplGlfw_InitForVulkan(g->window, true);
  ImGui_ImplVulkan_InitInfo init_info = {};
  init_info.ApiVersion = VK_API_VERSION_1_1;
  init_info.Instance = context->instance;
  init_info.PhysicalDevice = context->physical_device;
  init_info.Device = context->device;
  init_info.QueueFamily = context->queue_family;
  init_info.Queue = context->queue;
  // The backend creates its own descriptor pool of this size.
  init_info.DescriptorPoolSize =
      IMGUI_IMPL_VULKAN_MINIMUM_IMAGE_SAMPLER_POOL_SIZE;
  init_info.MinImageCount = context->min_image_count;
  init_info.ImageCount = context->image_count;
  init_info.PipelineInfoMain.RenderPass = context->render_pass;
  init_info.PipelineInfoMain.Subpass = 0;
  init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
  init_info.CheckVkResultFn = vulkan_check;
  ImGui_ImplVulkan_Init(&init_info);
}

void gui_create_frame() {
  ImGui_ImplVulkan_NewFrame();
  ImGui_ImplGlfw_NewFrame();
  ImGui::NewFrame();
}

void gui_render_frame() {
  ImGui::Render();
  const VkCommandBuffer command_buffer = vulkan_frame_command_buffer();
  ImDrawData* const draw_data = ImGui::GetDrawData();
  const bool is_minimized =
      draw_data->DisplaySize.x <= 0.0f || draw_data->DisplaySize.y <= 0.0f;
  if (command_buffer != VK_NULL_HANDLE && !is_minimized) {
    ImGui_ImplVulkan_RenderDrawData(draw_data, command_buffer);
  }
}

void gui_cleanup() {
  vulkan_check(vkDeviceWaitIdle(vulkan_context()->device));
  ImGui_ImplVulkan_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
}
