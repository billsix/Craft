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

// The Vulkan graphics backend (see gfx.h). It owns the instance, device,
// swapchain, depth buffer, render pass and frame pacing, clears each frame,
// and draws the sky and the blocks with the shaders in shaders/vulkan/,
// compiled to SPIR-V at build time. The other draw calls record nothing yet;
// the plan is in tasks/vulkan-renderer.md.

#include "config.h"

#ifdef ENABLE_VULKAN_RENDERER

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include "tinycthread.h"

#include "map.h"
#include "sign.h"

#include "main.h"

#include "block_texture.h"
#include "gfx.h"
#include "util.h"
#include "vulkan_render.h"

// Frames the CPU may record while the GPU still draws earlier ones.
enum { FRAMES_IN_FLIGHT = 2, MAX_SWAPCHAIN_IMAGES = 8 };

typedef struct {
  VkBuffer buffer;
  VkDeviceMemory memory;
} Vertex_Buffer;

typedef struct {
  VkImage image;
  VkDeviceMemory memory;
  VkImageView view;
} Texture;

// The push constants every pipeline shares: the uniforms of the OpenGL
// shaders, laid out as the Constants block in shaders/vulkan/constants.glsl.
typedef struct {
  float matrix[16];
  float camera[3];
  float fog_distance;
  float timer;
  float daylight;
  int32_t ortho;
  int32_t enable_ambient_occlusion;
} Vulkan_Constants;

// A chunk vertex is 10 floats: position (3), normal (3), then uv (4); a sky
// vertex is 8: position (3), normal (3), uv (2). The sky is 512 triangles.
enum {
  CHUNK_VERTEX_FLOATS = 10,
  SKY_VERTEX_FLOATS = 8,
  NORMAL_OFFSET = 3,
  UV_OFFSET = 6,
  VERTICES_PER_FACE = 6,
  SKY_VERTICES = 512 * 3
};

// Each shader in shaders/vulkan/ as SPIR-V, from the headers the build
// generates with glslc -mfmt=c.
static const uint32_t sky_vert_spv[] =
#include "sky_vert.spv.h"
    ;
static const uint32_t sky_frag_spv[] =
#include "sky_frag.spv.h"
    ;
static const uint32_t block_vert_spv[] =
#include "block_vert.spv.h"
    ;
static const uint32_t block_frag_spv[] =
#include "block_frag.spv.h"
    ;

static Vulkan_Context context;
static VkSurfaceKHR surface;

static VkSwapchainKHR swapchain;
static VkFormat color_format;
static VkExtent2D extent;
static VkImage swapchain_images[MAX_SWAPCHAIN_IMAGES];
static VkImageView swapchain_views[MAX_SWAPCHAIN_IMAGES];
static VkFramebuffer framebuffers[MAX_SWAPCHAIN_IMAGES];
static VkSemaphore render_complete[MAX_SWAPCHAIN_IMAGES];
static bool swapchain_stale;

static VkFormat depth_format;
static VkImage depth_image;
static VkDeviceMemory depth_memory;
static VkImageView depth_view;

static VkCommandPool command_pool;
static VkCommandBuffer command_buffers[FRAMES_IN_FLIGHT];
static VkFence frame_done[FRAMES_IN_FLIGHT];
static VkSemaphore image_acquired[FRAMES_IN_FLIGHT];
static uint32_t frame;
static uint32_t image_index;
static bool frame_active;

// The scissor that gfx_clear_color_buffer and gfx_clear_depth_buffer
// honour, as glClear does: a rectangle in pixels from the window's
// bottom-left corner, used while scissor_enabled is set.
static bool scissor_enabled;
static int scissor_rect[4];

// Buffer handle h is vertex_buffers[h - 1]; a freed slot holds
// VK_NULL_HANDLE and is reused. A deleted buffer waits in doomed[f] until
// frame slot f's fence shows the GPU no longer reads it.
static Vertex_Buffer* vertex_buffers;
static uint32_t vertex_buffer_capacity;
static uint32_t* doomed[FRAMES_IN_FLIGHT];
static uint32_t doomed_count[FRAMES_IN_FLIGHT];
static uint32_t doomed_capacity[FRAMES_IN_FLIGHT];

// The viewport gfx_viewport last set, in pixels from the window's
// bottom-left corner as glViewport takes it; zero width means the whole frame.
static int viewport_rect[4];

static bool anisotropy_supported;
static float max_anisotropy = 1.0f;

// Binding 0 of the descriptor set is the block texture, binding 1 the sky.
// descriptor_sets[0] samples the blocks with the nearest texel of level 0,
// descriptor_sets[1] with trilinear, anisotropic filtering over the mip
// levels; do_mipmapping picks one at each draw.
static Texture block_texture;
static Texture sky_texture;
static VkSampler block_sampler_nearest;
static VkSampler block_sampler_mipmapped;
static VkSampler sky_sampler;
static VkDescriptorSetLayout descriptor_set_layout;
static VkDescriptorPool descriptor_pool;
static VkDescriptorSet descriptor_sets[2];
static VkPipelineLayout pipeline_layout;
static VkPipeline sky_pipeline;
static VkPipeline block_pipeline;
static Vulkan_Constants constants;

void vulkan_check(VkResult result) {
  if (result < 0) {
    fprintf(stderr, "Vulkan error: VkResult %d\n", (int)result);
    exit(1);
  }
}

const Vulkan_Context* vulkan_context(void) { return &context; }

VkCommandBuffer vulkan_frame_command_buffer(void) {
  return frame_active ? command_buffers[frame] : VK_NULL_HANDLE;
}

static uint32_t find_memory_type(uint32_t type_bits,
                                 VkMemoryPropertyFlags properties) {
  VkPhysicalDeviceMemoryProperties memory;
  vkGetPhysicalDeviceMemoryProperties(context.physical_device, &memory);
  for (uint32_t i = 0; i < memory.memoryTypeCount; i++) {
    if ((type_bits & (1u << i)) &&
        (memory.memoryTypes[i].propertyFlags & properties) == properties) {
      return i;
    }
  }
  fprintf(stderr, "Vulkan: no memory type with properties 0x%x\n", properties);
  exit(1);
}

static void create_instance(void) {
  uint32_t glfw_extension_count = 0;
  const char** glfw_extensions =
      glfwGetRequiredInstanceExtensions(&glfw_extension_count);
  if (!glfw_extensions) {
    fprintf(stderr, "Vulkan: GLFW found no window-system support\n");
    exit(1);
  }
  const VkApplicationInfo application = {
      .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "Craft",
      .apiVersion = VK_API_VERSION_1_1};
  const VkInstanceCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &application,
      .enabledExtensionCount = glfw_extension_count,
      .ppEnabledExtensionNames = glfw_extensions};
  vulkan_check(vkCreateInstance(&create_info, NULL, &context.instance));
}

// Returns the graphics queue family of device that can also present to
// the surface, or UINT32_MAX when it has none.
static uint32_t present_queue_family(VkPhysicalDevice device) {
  uint32_t count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, NULL);
  VkQueueFamilyProperties* const families =
      malloc_or_exit(sizeof(VkQueueFamilyProperties) * count);
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families);
  uint32_t found = UINT32_MAX;
  for (uint32_t i = 0; i < count && found == UINT32_MAX; i++) {
    VkBool32 can_present = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &can_present);
    if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && can_present) {
      found = i;
    }
  }
  free(families);
  return found;
}

// Picks a device that can draw to the surface: the first GPU, else
// the first software rasterizer (lavapipe, in the container).
static void pick_physical_device(void) {
  uint32_t count = 0;
  vulkan_check(vkEnumeratePhysicalDevices(context.instance, &count, NULL));
  if (count == 0) {
    fprintf(stderr, "Vulkan: no physical device\n");
    exit(1);
  }
  VkPhysicalDevice* const devices =
      malloc_or_exit(sizeof(VkPhysicalDevice) * count);
  vulkan_check(vkEnumeratePhysicalDevices(context.instance, &count, devices));
  context.physical_device = VK_NULL_HANDLE;
  for (uint32_t i = 0; i < count; i++) {
    const uint32_t family = present_queue_family(devices[i]);
    if (family == UINT32_MAX) {
      continue;
    }
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(devices[i], &properties);
    const bool is_cpu = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    if (context.physical_device == VK_NULL_HANDLE || !is_cpu) {
      context.physical_device = devices[i];
      context.queue_family = family;
      if (!is_cpu) {
        break;
      }
    }
  }
  free(devices);
  if (context.physical_device == VK_NULL_HANDLE) {
    fprintf(stderr, "Vulkan: no device can present to the window\n");
    exit(1);
  }
  VkPhysicalDeviceProperties properties;
  vkGetPhysicalDeviceProperties(context.physical_device, &properties);
  printf("Vulkan device: %s\n", properties.deviceName);
}

static void create_device(void) {
  const float priority = 1.0f;
  const VkDeviceQueueCreateInfo queue_info = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = context.queue_family,
      .queueCount = 1,
      .pQueuePriorities = &priority};
  const char* const extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
  VkPhysicalDeviceFeatures supported;
  vkGetPhysicalDeviceFeatures(context.physical_device, &supported);
  anisotropy_supported = supported.samplerAnisotropy == VK_TRUE;
  if (anisotropy_supported) {
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(context.physical_device, &properties);
    max_anisotropy = MIN_NUMBER(properties.limits.maxSamplerAnisotropy, 16.0f);
  }
  const VkPhysicalDeviceFeatures enabled = {.samplerAnisotropy =
                                                supported.samplerAnisotropy};
  const VkDeviceCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &queue_info,
      .enabledExtensionCount = 1,
      .ppEnabledExtensionNames = extensions,
      .pEnabledFeatures = &enabled};
  vulkan_check(vkCreateDevice(context.physical_device,
                              &create_info,
                              NULL,
                              &context.device));
  vkGetDeviceQueue(context.device, context.queue_family, 0, &context.queue);
}

static void pick_formats(void) {
  uint32_t count = 0;
  vulkan_check(vkGetPhysicalDeviceSurfaceFormatsKHR(context.physical_device,
                                                    surface,
                                                    &count,
                                                    NULL));
  VkSurfaceFormatKHR* const formats =
      malloc_or_exit(sizeof(VkSurfaceFormatKHR) * count);
  vulkan_check(vkGetPhysicalDeviceSurfaceFormatsKHR(context.physical_device,
                                                    surface,
                                                    &count,
                                                    formats));
  // A UNORM format, as OpenGL's default framebuffer is: the shaders were
  // written for colours that are not sRGB-encoded on the way out.
  color_format = formats[0].format;
  for (uint32_t i = 0; i < count; i++) {
    if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM ||
        formats[i].format == VK_FORMAT_R8G8B8A8_UNORM) {
      color_format = formats[i].format;
      break;
    }
  }
  free(formats);

  const VkFormat depth_candidates[] = {VK_FORMAT_D32_SFLOAT,
                                       VK_FORMAT_D24_UNORM_S8_UINT,
                                       VK_FORMAT_D16_UNORM};
  depth_format = VK_FORMAT_UNDEFINED;
  for (size_t i = 0; i < sizeof(depth_candidates) / sizeof(depth_candidates[0]);
       i++) {
    VkFormatProperties properties;
    vkGetPhysicalDeviceFormatProperties(context.physical_device,
                                        depth_candidates[i],
                                        &properties);
    if (properties.optimalTilingFeatures &
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
      depth_format = depth_candidates[i];
      break;
    }
  }
  if (depth_format == VK_FORMAT_UNDEFINED) {
    fprintf(stderr, "Vulkan: no depth format\n");
    exit(1);
  }
}

static void create_render_pass(void) {
  const VkAttachmentDescription attachments[] = {
      {.format = color_format,
       .samples = VK_SAMPLE_COUNT_1_BIT,
       .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
       .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
       .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
       .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
       .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
       .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR},
      {.format = depth_format,
       .samples = VK_SAMPLE_COUNT_1_BIT,
       .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
       .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
       .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
       .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
       .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
       .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}};
  const VkAttachmentReference color_reference = {
      .attachment = 0,
      .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
  const VkAttachmentReference depth_reference = {
      .attachment = 1,
      .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
  const VkSubpassDescription subpass = {
      .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
      .colorAttachmentCount = 1,
      .pColorAttachments = &color_reference,
      .pDepthStencilAttachment = &depth_reference};
  // The one depth image is shared by every frame in flight: a frame's depth
  // writes wait for the previous frame's.
  const VkSubpassDependency dependency = {
      .srcSubpass = VK_SUBPASS_EXTERNAL,
      .dstSubpass = 0,
      .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                      VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
      .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                      VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
      .srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
      .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                       VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
  const VkRenderPassCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
      .attachmentCount = 2,
      .pAttachments = attachments,
      .subpassCount = 1,
      .pSubpasses = &subpass,
      .dependencyCount = 1,
      .pDependencies = &dependency};
  vulkan_check(vkCreateRenderPass(context.device,
                                  &create_info,
                                  NULL,
                                  &context.render_pass));
}

static VkImageView create_view(VkImage image,
                               VkFormat format,
                               VkImageAspectFlags aspect) {
  const VkImageViewCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = image,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = format,
      .subresourceRange = {.aspectMask = aspect,
                           .levelCount = 1,
                           .layerCount = 1}};
  VkImageView view;
  vulkan_check(vkCreateImageView(context.device, &create_info, NULL, &view));
  return view;
}

static void create_depth_buffer(void) {
  const VkImageCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D,
      .format = depth_format,
      .extent = {.width = extent.width, .height = extent.height, .depth = 1},
      .mipLevels = 1,
      .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
  vulkan_check(vkCreateImage(context.device, &create_info, NULL, &depth_image));
  VkMemoryRequirements requirements;
  vkGetImageMemoryRequirements(context.device, depth_image, &requirements);
  const VkMemoryAllocateInfo allocate_info = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = requirements.size,
      .memoryTypeIndex = find_memory_type(requirements.memoryTypeBits,
                                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
  vulkan_check(
      vkAllocateMemory(context.device, &allocate_info, NULL, &depth_memory));
  vulkan_check(vkBindImageMemory(context.device, depth_image, depth_memory, 0));
  const VkImageAspectFlags aspect =
      depth_format == VK_FORMAT_D24_UNORM_S8_UINT
          ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT
          : VK_IMAGE_ASPECT_DEPTH_BIT;
  depth_view = create_view(depth_image, depth_format, aspect);
}

static VkPresentModeKHR pick_present_mode(void) {
  if (VSYNC) {
    return VK_PRESENT_MODE_FIFO_KHR;
  }
  uint32_t count = 0;
  vulkan_check(
      vkGetPhysicalDeviceSurfacePresentModesKHR(context.physical_device,
                                                surface,
                                                &count,
                                                NULL));
  VkPresentModeKHR* const modes =
      malloc_or_exit(sizeof(VkPresentModeKHR) * count);
  vulkan_check(
      vkGetPhysicalDeviceSurfacePresentModesKHR(context.physical_device,
                                                surface,
                                                &count,
                                                modes));
  VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
  for (uint32_t i = 0; i < count; i++) {
    if (modes[i] == VK_PRESENT_MODE_MAILBOX_KHR ||
        (modes[i] == VK_PRESENT_MODE_IMMEDIATE_KHR &&
         mode == VK_PRESENT_MODE_FIFO_KHR)) {
      mode = modes[i];
    }
  }
  free(modes);
  return mode;
}

// Creates the swapchain and what depends on its size, for a window whose
// framebuffer is width by height pixels.
static void create_swapchain(int width, int height) {
  VkSurfaceCapabilitiesKHR capabilities;
  vulkan_check(
      vkGetPhysicalDeviceSurfaceCapabilitiesKHR(context.physical_device,
                                                surface,
                                                &capabilities));
  if (capabilities.currentExtent.width != UINT32_MAX) {
    extent = capabilities.currentExtent;
  } else {
    extent.width = MIN_NUMBER(
        MAX_NUMBER((uint32_t)width, capabilities.minImageExtent.width),
        capabilities.maxImageExtent.width);
    extent.height = MIN_NUMBER(
        MAX_NUMBER((uint32_t)height, capabilities.minImageExtent.height),
        capabilities.maxImageExtent.height);
  }
  context.min_image_count = MAX_NUMBER(2u, capabilities.minImageCount);
  uint32_t requested = context.min_image_count + 1;
  if (capabilities.maxImageCount > 0) {
    requested = MIN_NUMBER(requested, capabilities.maxImageCount);
  }
  requested = MIN_NUMBER(requested, (uint32_t)MAX_SWAPCHAIN_IMAGES);
  const VkSwapchainCreateInfoKHR create_info = {
      .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
      .surface = surface,
      .minImageCount = requested,
      .imageFormat = color_format,
      .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
      .imageExtent = extent,
      .imageArrayLayers = 1,
      .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
      .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .preTransform = capabilities.currentTransform,
      .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
      .presentMode = pick_present_mode(),
      .clipped = VK_TRUE};
  vulkan_check(
      vkCreateSwapchainKHR(context.device, &create_info, NULL, &swapchain));
  vulkan_check(vkGetSwapchainImagesKHR(context.device,
                                       swapchain,
                                       &context.image_count,
                                       NULL));
  if (context.image_count > MAX_SWAPCHAIN_IMAGES) {
    fprintf(stderr,
            "Vulkan: %u swapchain images, more than %d\n",
            context.image_count,
            MAX_SWAPCHAIN_IMAGES);
    exit(1);
  }
  vulkan_check(vkGetSwapchainImagesKHR(context.device,
                                       swapchain,
                                       &context.image_count,
                                       swapchain_images));
  create_depth_buffer();
  const VkSemaphoreCreateInfo semaphore_info = {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (uint32_t i = 0; i < context.image_count; i++) {
    swapchain_views[i] = create_view(swapchain_images[i],
                                     color_format,
                                     VK_IMAGE_ASPECT_COLOR_BIT);
    const VkImageView views[] = {swapchain_views[i], depth_view};
    const VkFramebufferCreateInfo framebuffer_info = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
        .renderPass = context.render_pass,
        .attachmentCount = 2,
        .pAttachments = views,
        .width = extent.width,
        .height = extent.height,
        .layers = 1};
    vulkan_check(vkCreateFramebuffer(context.device,
                                     &framebuffer_info,
                                     NULL,
                                     &framebuffers[i]));
    vulkan_check(vkCreateSemaphore(context.device,
                                   &semaphore_info,
                                   NULL,
                                   &render_complete[i]));
  }
  swapchain_stale = false;
}

static void destroy_swapchain(void) {
  for (uint32_t i = 0; i < context.image_count; i++) {
    vkDestroySemaphore(context.device, render_complete[i], NULL);
    vkDestroyFramebuffer(context.device, framebuffers[i], NULL);
    vkDestroyImageView(context.device, swapchain_views[i], NULL);
  }
  vkDestroyImageView(context.device, depth_view, NULL);
  vkDestroyImage(context.device, depth_image, NULL);
  vkFreeMemory(context.device, depth_memory, NULL);
  vkDestroySwapchainKHR(context.device, swapchain, NULL);
}

static void create_frames(void) {
  const VkCommandPoolCreateInfo pool_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
      .queueFamilyIndex = context.queue_family};
  vulkan_check(
      vkCreateCommandPool(context.device, &pool_info, NULL, &command_pool));
  const VkCommandBufferAllocateInfo allocate_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = command_pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = FRAMES_IN_FLIGHT};
  vulkan_check(vkAllocateCommandBuffers(context.device,
                                        &allocate_info,
                                        command_buffers));
  const VkFenceCreateInfo fence_info = {
      .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
      .flags = VK_FENCE_CREATE_SIGNALED_BIT};
  const VkSemaphoreCreateInfo semaphore_info = {
      .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
    vulkan_check(
        vkCreateFence(context.device, &fence_info, NULL, &frame_done[i]));
    vulkan_check(vkCreateSemaphore(context.device,
                                   &semaphore_info,
                                   NULL,
                                   &image_acquired[i]));
  }
}

// Creates a host-visible, coherent buffer of size bytes for usage, holding
// data when data is not NULL.
static void create_host_buffer(VkDeviceSize size,
                               VkBufferUsageFlags usage,
                               const void* const data,
                               VkBuffer* buffer,
                               VkDeviceMemory* memory) {
  const VkBufferCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = MAX_NUMBER(size, (VkDeviceSize)1),
      .usage = usage,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
  vulkan_check(vkCreateBuffer(context.device, &create_info, NULL, buffer));
  VkMemoryRequirements requirements;
  vkGetBufferMemoryRequirements(context.device, *buffer, &requirements);
  const VkMemoryAllocateInfo allocate_info = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = requirements.size,
      .memoryTypeIndex =
          find_memory_type(requirements.memoryTypeBits,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
  vulkan_check(vkAllocateMemory(context.device, &allocate_info, NULL, memory));
  vulkan_check(vkBindBufferMemory(context.device, *buffer, *memory, 0));
  if (data && size > 0) {
    void* mapped;
    vulkan_check(vkMapMemory(context.device, *memory, 0, size, 0, &mapped));
    memcpy(mapped, data, (size_t)size);
    vkUnmapMemory(context.device, *memory);
  }
}

// Creates an RGBA8 texture, width by height texels with layers layers and
// mips mip levels, and fills it from pixels: one copy region per entry of
// regions, offsets into pixels. Waits for the upload to finish.
static Texture create_texture(uint32_t width,
                              uint32_t height,
                              uint32_t layers,
                              uint32_t mips,
                              const unsigned char* const pixels,
                              VkDeviceSize bytes,
                              const VkBufferImageCopy* const regions,
                              uint32_t region_count) {
  Texture texture;
  const VkImageCreateInfo image_info = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .extent = {.width = width, .height = height, .depth = 1},
      .mipLevels = mips,
      .arrayLayers = layers,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
  vulkan_check(
      vkCreateImage(context.device, &image_info, NULL, &texture.image));
  VkMemoryRequirements requirements;
  vkGetImageMemoryRequirements(context.device, texture.image, &requirements);
  const VkMemoryAllocateInfo allocate_info = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = requirements.size,
      .memoryTypeIndex = find_memory_type(requirements.memoryTypeBits,
                                          VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
  vulkan_check(
      vkAllocateMemory(context.device, &allocate_info, NULL, &texture.memory));
  vulkan_check(
      vkBindImageMemory(context.device, texture.image, texture.memory, 0));

  VkBuffer staging;
  VkDeviceMemory staging_memory;
  create_host_buffer(bytes,
                     VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                     pixels,
                     &staging,
                     &staging_memory);
  const VkCommandBufferAllocateInfo command_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = command_pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = 1};
  VkCommandBuffer commands;
  vulkan_check(
      vkAllocateCommandBuffers(context.device, &command_info, &commands));
  const VkCommandBufferBeginInfo begin_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  vulkan_check(vkBeginCommandBuffer(commands, &begin_info));
  const VkImageSubresourceRange everything = {
      .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
      .levelCount = mips,
      .layerCount = layers};
  const VkImageMemoryBarrier to_transfer = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
      .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
      .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = texture.image,
      .subresourceRange = everything};
  vkCmdPipelineBarrier(commands,
                       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
                       0,
                       0,
                       NULL,
                       0,
                       NULL,
                       1,
                       &to_transfer);
  vkCmdCopyBufferToImage(commands,
                         staging,
                         texture.image,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         region_count,
                         regions);
  const VkImageMemoryBarrier to_shader = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
      .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
      .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
      .oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      .newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = texture.image,
      .subresourceRange = everything};
  vkCmdPipelineBarrier(commands,
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                       0,
                       0,
                       NULL,
                       0,
                       NULL,
                       1,
                       &to_shader);
  vulkan_check(vkEndCommandBuffer(commands));
  const VkSubmitInfo submit_info = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                                    .commandBufferCount = 1,
                                    .pCommandBuffers = &commands};
  vulkan_check(vkQueueSubmit(context.queue, 1, &submit_info, VK_NULL_HANDLE));
  vulkan_check(vkQueueWaitIdle(context.queue));
  vkFreeCommandBuffers(context.device, command_pool, 1, &commands);
  vkDestroyBuffer(context.device, staging, NULL);
  vkFreeMemory(context.device, staging_memory, NULL);

  const VkImageViewCreateInfo view_info = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = texture.image,
      .viewType =
          layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .subresourceRange = everything};
  vulkan_check(
      vkCreateImageView(context.device, &view_info, NULL, &texture.view));
  return texture;
}

static void destroy_texture(const Texture* const texture) {
  vkDestroyImageView(context.device, texture->view, NULL);
  vkDestroyImage(context.device, texture->image, NULL);
  vkFreeMemory(context.device, texture->memory, NULL);
}

// The block texture's mip levels as build_block_texture hands them over,
// collected for one upload.
typedef struct {
  unsigned char* pixels;
  VkDeviceSize bytes;
  VkBufferImageCopy regions[TILE_MIP_LEVELS];
} Block_Upload;

static void collect_block_mip_level(int mip,
                                    unsigned int size,
                                    const unsigned char* const layers,
                                    void* user) {
  Block_Upload* const upload = user;
  const size_t level_bytes = (size_t)size * size * 4 * ATLAS_TILES;
  memcpy(upload->pixels + upload->bytes, layers, level_bytes);
  upload->regions[mip] = (VkBufferImageCopy){
      .bufferOffset = upload->bytes,
      .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                           .mipLevel = (uint32_t)mip,
                           .layerCount = ATLAS_TILES},
      .imageExtent = {.width = size, .height = size, .depth = 1}};
  upload->bytes += level_bytes;
}

// The block texture (a layer per atlas tile, every mip level, built by the
// code the OpenGL backend uses) and the sky texture.
static void create_textures(void) {
  // Each mip level is a quarter of the one before, so all of them together
  // take less than 4/3 of level 0.
  const size_t level_0_bytes =
      (size_t)TILE_TEXELS * TILE_TEXELS * 4 * ATLAS_TILES;
  Block_Upload upload = {.pixels = malloc_or_exit(level_0_bytes * 4 / 3 + 1)};
  build_block_texture(TEXTURE_DIR "texture.png",
                      collect_block_mip_level,
                      &upload);
  block_texture = create_texture(TILE_TEXELS,
                                 TILE_TEXELS,
                                 ATLAS_TILES,
                                 TILE_MIP_LEVELS,
                                 upload.pixels,
                                 upload.bytes,
                                 upload.regions,
                                 TILE_MIP_LEVELS);
  free(upload.pixels);

  unsigned int width, height;
  unsigned char* const sky_pixels =
      decode_png_bottom_up(TEXTURE_DIR "sky.png", &width, &height);
  const VkBufferImageCopy sky_region = {
      .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                           .layerCount = 1},
      .imageExtent = {.width = width, .height = height, .depth = 1}};
  sky_texture = create_texture(width,
                               height,
                               1,
                               1,
                               sky_pixels,
                               (VkDeviceSize)width * height * 4,
                               &sky_region,
                               1);
  free(sky_pixels);
}

// The samplers match gl_render.c: the sky is linear and clamped; the blocks
// magnify to the nearest texel, and minify either to the nearest texel of
// level 0 or trilinearly and anisotropically over every level.
static void create_samplers(void) {
  const VkSamplerCreateInfo sky_info = {
      .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
      .magFilter = VK_FILTER_LINEAR,
      .minFilter = VK_FILTER_LINEAR,
      .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
      .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
  vulkan_check(vkCreateSampler(context.device, &sky_info, NULL, &sky_sampler));
  const VkSamplerCreateInfo nearest_info = {
      .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
      .magFilter = VK_FILTER_NEAREST,
      .minFilter = VK_FILTER_NEAREST,
      .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
      .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .maxLod = 0.0f};
  vulkan_check(vkCreateSampler(context.device,
                               &nearest_info,
                               NULL,
                               &block_sampler_nearest));
  const VkSamplerCreateInfo mipmapped_info = {
      .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
      .magFilter = VK_FILTER_NEAREST,
      .minFilter = VK_FILTER_LINEAR,
      .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
      .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
      .anisotropyEnable = anisotropy_supported ? VK_TRUE : VK_FALSE,
      .maxAnisotropy = max_anisotropy,
      .maxLod = (float)(TILE_MIP_LEVELS - 1)};
  vulkan_check(vkCreateSampler(context.device,
                               &mipmapped_info,
                               NULL,
                               &block_sampler_mipmapped));
}

static void create_descriptors(void) {
  const VkDescriptorSetLayoutBinding bindings[2] = {
      {.binding = 0,
       .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
       .descriptorCount = 1,
       .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT},
      {.binding = 1,
       .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
       .descriptorCount = 1,
       .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT}};
  const VkDescriptorSetLayoutCreateInfo layout_info = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .bindingCount = 2,
      .pBindings = bindings};
  vulkan_check(vkCreateDescriptorSetLayout(context.device,
                                           &layout_info,
                                           NULL,
                                           &descriptor_set_layout));
  const VkDescriptorPoolSize pool_size = {
      .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
      .descriptorCount = 4};
  const VkDescriptorPoolCreateInfo pool_info = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
      .maxSets = 2,
      .poolSizeCount = 1,
      .pPoolSizes = &pool_size};
  vulkan_check(vkCreateDescriptorPool(context.device,
                                      &pool_info,
                                      NULL,
                                      &descriptor_pool));
  const VkDescriptorSetLayout layouts[2] = {descriptor_set_layout,
                                            descriptor_set_layout};
  const VkDescriptorSetAllocateInfo allocate_info = {
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
      .descriptorPool = descriptor_pool,
      .descriptorSetCount = 2,
      .pSetLayouts = layouts};
  vulkan_check(vkAllocateDescriptorSets(context.device,
                                        &allocate_info,
                                        descriptor_sets));
  const VkSampler block_samplers[2] = {block_sampler_nearest,
                                       block_sampler_mipmapped};
  for (uint32_t i = 0; i < 2; i++) {
    const VkDescriptorImageInfo images[2] = {
        {.sampler = block_samplers[i],
         .imageView = block_texture.view,
         .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {.sampler = sky_sampler,
         .imageView = sky_texture.view,
         .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    const VkWriteDescriptorSet writes[2] = {
        {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
         .dstSet = descriptor_sets[i],
         .dstBinding = 0,
         .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         .pImageInfo = &images[0]},
        {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
         .dstSet = descriptor_sets[i],
         .dstBinding = 1,
         .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         .pImageInfo = &images[1]}};
    vkUpdateDescriptorSets(context.device, 2, writes, 0, NULL);
  }
}

static VkShaderModule create_shader_module(const uint32_t* const code,
                                           size_t bytes) {
  const VkShaderModuleCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
      .codeSize = bytes,
      .pCode = code};
  VkShaderModule module;
  vulkan_check(
      vkCreateShaderModule(context.device, &create_info, NULL, &module));
  return module;
}

// A pipeline drawing triangles from one vertex buffer of floats_per_vertex
// floats, with depth test and write, back faces culled, the viewport and
// scissor set at each draw, as gl_render.c's global state draws.
static VkPipeline create_pipeline(
    const uint32_t* const vertex_code,
    size_t vertex_bytes,
    const uint32_t* const fragment_code,
    size_t fragment_bytes,
    uint32_t floats_per_vertex,
    const VkVertexInputAttributeDescription* const attributes,
    uint32_t attribute_count) {
  const VkShaderModule vertex = create_shader_module(vertex_code, vertex_bytes);
  const VkShaderModule fragment =
      create_shader_module(fragment_code, fragment_bytes);
  const VkPipelineShaderStageCreateInfo stages[2] = {
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
       .stage = VK_SHADER_STAGE_VERTEX_BIT,
       .module = vertex,
       .pName = "main"},
      {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
       .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
       .module = fragment,
       .pName = "main"}};
  const VkVertexInputBindingDescription binding = {
      .binding = 0,
      .stride = (uint32_t)sizeof(float) * floats_per_vertex,
      .inputRate = VK_VERTEX_INPUT_RATE_VERTEX};
  const VkPipelineVertexInputStateCreateInfo vertex_input = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
      .vertexBindingDescriptionCount = 1,
      .pVertexBindingDescriptions = &binding,
      .vertexAttributeDescriptionCount = attribute_count,
      .pVertexAttributeDescriptions = attributes};
  const VkPipelineInputAssemblyStateCreateInfo input_assembly = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
      .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
  const VkPipelineViewportStateCreateInfo viewport_state = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
      .viewportCount = 1,
      .scissorCount = 1};
  // With the viewport's height negative (see set_viewport_and_scissor),
  // counter-clockwise faces are the front faces, as in OpenGL.
  const VkPipelineRasterizationStateCreateInfo rasterization = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
      .polygonMode = VK_POLYGON_MODE_FILL,
      .cullMode = VK_CULL_MODE_BACK_BIT,
      .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
      .lineWidth = 1.0f};
  const VkPipelineMultisampleStateCreateInfo multisample = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
      .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT};
  const VkPipelineDepthStencilStateCreateInfo depth = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
      .depthTestEnable = VK_TRUE,
      .depthWriteEnable = VK_TRUE,
      .depthCompareOp = VK_COMPARE_OP_LESS};
  const VkPipelineColorBlendAttachmentState blend_attachment = {
      .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT};
  const VkPipelineColorBlendStateCreateInfo blend = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
      .attachmentCount = 1,
      .pAttachments = &blend_attachment};
  const VkDynamicState dynamic_states[2] = {VK_DYNAMIC_STATE_VIEWPORT,
                                            VK_DYNAMIC_STATE_SCISSOR};
  const VkPipelineDynamicStateCreateInfo dynamic = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
      .dynamicStateCount = 2,
      .pDynamicStates = dynamic_states};
  const VkGraphicsPipelineCreateInfo create_info = {
      .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
      .stageCount = 2,
      .pStages = stages,
      .pVertexInputState = &vertex_input,
      .pInputAssemblyState = &input_assembly,
      .pViewportState = &viewport_state,
      .pRasterizationState = &rasterization,
      .pMultisampleState = &multisample,
      .pDepthStencilState = &depth,
      .pColorBlendState = &blend,
      .pDynamicState = &dynamic,
      .layout = pipeline_layout,
      .renderPass = context.render_pass};
  VkPipeline pipeline;
  vulkan_check(vkCreateGraphicsPipelines(context.device,
                                         VK_NULL_HANDLE,
                                         1,
                                         &create_info,
                                         NULL,
                                         &pipeline));
  vkDestroyShaderModule(context.device, vertex, NULL);
  vkDestroyShaderModule(context.device, fragment, NULL);
  return pipeline;
}

static void create_pipelines(void) {
  const VkPushConstantRange push_range = {
      .stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
      .size = sizeof(Vulkan_Constants)};
  const VkPipelineLayoutCreateInfo layout_info = {
      .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
      .setLayoutCount = 1,
      .pSetLayouts = &descriptor_set_layout,
      .pushConstantRangeCount = 1,
      .pPushConstantRanges = &push_range};
  vulkan_check(vkCreatePipelineLayout(context.device,
                                      &layout_info,
                                      NULL,
                                      &pipeline_layout));
  const VkVertexInputAttributeDescription sky_attributes[2] = {
      {.location = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
      {.location = 2,
       .format = VK_FORMAT_R32G32_SFLOAT,
       .offset = sizeof(float) * UV_OFFSET}};
  sky_pipeline = create_pipeline(sky_vert_spv,
                                 sizeof(sky_vert_spv),
                                 sky_frag_spv,
                                 sizeof(sky_frag_spv),
                                 SKY_VERTEX_FLOATS,
                                 sky_attributes,
                                 2);
  const VkVertexInputAttributeDescription block_attributes[3] = {
      {.location = 0, .format = VK_FORMAT_R32G32B32_SFLOAT, .offset = 0},
      {.location = 1,
       .format = VK_FORMAT_R32G32B32_SFLOAT,
       .offset = sizeof(float) * NORMAL_OFFSET},
      {.location = 2,
       .format = VK_FORMAT_R32G32B32A32_SFLOAT,
       .offset = sizeof(float) * UV_OFFSET}};
  block_pipeline = create_pipeline(block_vert_spv,
                                   sizeof(block_vert_spv),
                                   block_frag_spv,
                                   sizeof(block_frag_spv),
                                   CHUNK_VERTEX_FLOATS,
                                   block_attributes,
                                   3);
}

int gfx_init(void) {
  if (!glfwVulkanSupported()) {
    fprintf(stderr, "GLFW: Vulkan not supported\n");
    return -1;
  }
  create_instance();
  vulkan_check(
      glfwCreateWindowSurface(context.instance, g->window, NULL, &surface));
  pick_physical_device();
  create_device();
  pick_formats();
  create_render_pass();
  create_frames();
  int width, height;
  glfwGetFramebufferSize(g->window, &width, &height);
  create_swapchain(width, height);
  create_textures();
  create_samplers();
  create_descriptors();
  create_pipelines();
  return 0;
}

static void free_doomed_buffers(uint32_t slot) {
  for (uint32_t i = 0; i < doomed_count[slot]; i++) {
    Vertex_Buffer* const doomed_buffer = &vertex_buffers[doomed[slot][i] - 1];
    vkDestroyBuffer(context.device, doomed_buffer->buffer, NULL);
    vkFreeMemory(context.device, doomed_buffer->memory, NULL);
    doomed_buffer->buffer = VK_NULL_HANDLE;
    doomed_buffer->memory = VK_NULL_HANDLE;
  }
  doomed_count[slot] = 0;
}

void gfx_shutdown(void) {
  vulkan_check(vkDeviceWaitIdle(context.device));
  for (uint32_t slot = 0; slot < FRAMES_IN_FLIGHT; slot++) {
    free_doomed_buffers(slot);
    free(doomed[slot]);
    vkDestroySemaphore(context.device, image_acquired[slot], NULL);
    vkDestroyFence(context.device, frame_done[slot], NULL);
  }
  for (uint32_t i = 0; i < vertex_buffer_capacity; i++) {
    vkDestroyBuffer(context.device, vertex_buffers[i].buffer, NULL);
    vkFreeMemory(context.device, vertex_buffers[i].memory, NULL);
  }
  free(vertex_buffers);
  vkDestroyPipeline(context.device, block_pipeline, NULL);
  vkDestroyPipeline(context.device, sky_pipeline, NULL);
  vkDestroyPipelineLayout(context.device, pipeline_layout, NULL);
  vkDestroyDescriptorPool(context.device, descriptor_pool, NULL);
  vkDestroyDescriptorSetLayout(context.device, descriptor_set_layout, NULL);
  vkDestroySampler(context.device, block_sampler_mipmapped, NULL);
  vkDestroySampler(context.device, block_sampler_nearest, NULL);
  vkDestroySampler(context.device, sky_sampler, NULL);
  destroy_texture(&sky_texture);
  destroy_texture(&block_texture);
  vkDestroyCommandPool(context.device, command_pool, NULL);
  destroy_swapchain();
  vkDestroyRenderPass(context.device, context.render_pass, NULL);
  vkDestroyDevice(context.device, NULL);
  vkDestroySurfaceKHR(context.instance, surface, NULL);
  vkDestroyInstance(context.instance, NULL);
}

void gfx_begin_frame(void) {
  int width, height;
  glfwGetFramebufferSize(g->window, &width, &height);
  if (width == 0 || height == 0) {
    return;
  }
  if (swapchain_stale || (uint32_t)width != extent.width ||
      (uint32_t)height != extent.height) {
    vulkan_check(vkDeviceWaitIdle(context.device));
    destroy_swapchain();
    create_swapchain(width, height);
  }
  vulkan_check(vkWaitForFences(context.device,
                               1,
                               &frame_done[frame],
                               VK_TRUE,
                               UINT64_MAX));
  free_doomed_buffers(frame);
  const VkResult acquired = vkAcquireNextImageKHR(context.device,
                                                  swapchain,
                                                  UINT64_MAX,
                                                  image_acquired[frame],
                                                  VK_NULL_HANDLE,
                                                  &image_index);
  if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
    swapchain_stale = true;
    return;
  }
  vulkan_check(acquired);
  vulkan_check(vkResetFences(context.device, 1, &frame_done[frame]));

  const VkCommandBuffer command_buffer = command_buffers[frame];
  vulkan_check(vkResetCommandBuffer(command_buffer, 0));
  const VkCommandBufferBeginInfo begin_info = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  vulkan_check(vkBeginCommandBuffer(command_buffer, &begin_info));
  // Black, as gl_render.c sets glClearColor, and the far plane, the
  // OpenGL default glClearDepth.
  const VkClearValue clear_values[] = {
      {.color = {.float32 = {0.0f, 0.0f, 0.0f, 1.0f}}},
      {.depthStencil = {.depth = 1.0f, .stencil = 0}}};
  const VkRenderPassBeginInfo pass_info = {
      .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
      .renderPass = context.render_pass,
      .framebuffer = framebuffers[image_index],
      .renderArea = {.extent = extent},
      .clearValueCount = 2,
      .pClearValues = clear_values};
  vkCmdBeginRenderPass(command_buffer, &pass_info, VK_SUBPASS_CONTENTS_INLINE);
  frame_active = true;
}

void gfx_end_frame(void) {
  if (!frame_active) {
    return;
  }
  frame_active = false;
  const VkCommandBuffer command_buffer = command_buffers[frame];
  vkCmdEndRenderPass(command_buffer);
  vulkan_check(vkEndCommandBuffer(command_buffer));
  const VkPipelineStageFlags wait_stage =
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
  const VkSubmitInfo submit_info = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
      .waitSemaphoreCount = 1,
      .pWaitSemaphores = &image_acquired[frame],
      .pWaitDstStageMask = &wait_stage,
      .commandBufferCount = 1,
      .pCommandBuffers = &command_buffer,
      .signalSemaphoreCount = 1,
      .pSignalSemaphores = &render_complete[image_index]};
  vulkan_check(
      vkQueueSubmit(context.queue, 1, &submit_info, frame_done[frame]));
  const VkPresentInfoKHR present_info = {
      .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
      .waitSemaphoreCount = 1,
      .pWaitSemaphores = &render_complete[image_index],
      .swapchainCount = 1,
      .pSwapchains = &swapchain,
      .pImageIndices = &image_index};
  const VkResult presented = vkQueuePresentKHR(context.queue, &present_info);
  if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
    swapchain_stale = true;
  } else {
    vulkan_check(presented);
  }
  frame = (frame + 1) % FRAMES_IN_FLIGHT;
}

// Recorded by each draw call, as dynamic state of the pipeline it binds.
void gfx_viewport(int x, int y, int width, int height) {
  viewport_rect[0] = x;
  viewport_rect[1] = y;
  viewport_rect[2] = width;
  viewport_rect[3] = height;
}

// The scissor rectangle while the scissor test is on, else the whole frame,
// in Vulkan's pixels from the top-left corner, inside the frame.
static VkRect2D scissor_area(void) {
  VkRect2D rect = {.extent = extent};
  if (scissor_enabled) {
    // OpenGL counts y from the bottom; Vulkan from the top.
    const int top = (int)extent.height - scissor_rect[1] - scissor_rect[3];
    const int x = MIN_NUMBER(MAX_NUMBER(scissor_rect[0], 0), (int)extent.width);
    const int y = MIN_NUMBER(MAX_NUMBER(top, 0), (int)extent.height);
    rect.offset = (VkOffset2D){.x = x, .y = y};
    rect.extent = (VkExtent2D){
        .width = (uint32_t)MIN_NUMBER(MAX_NUMBER(scissor_rect[2], 0),
                                      (int)extent.width - x),
        .height = (uint32_t)MIN_NUMBER(MAX_NUMBER(scissor_rect[3], 0),
                                       (int)extent.height - y)};
  }
  return rect;
}

// Clears aspect in the scissor rectangle when the scissor test is on, else
// the whole frame, as glClear does.
static void clear(VkImageAspectFlags aspect) {
  if (!frame_active) {
    return;
  }
  const VkRect2D rect = scissor_area();
  if (rect.extent.width == 0 || rect.extent.height == 0) {
    return;
  }
  const VkClearAttachment attachment = {
      .aspectMask = aspect,
      .colorAttachment = 0,
      .clearValue = aspect == VK_IMAGE_ASPECT_COLOR_BIT
                        ? (VkClearValue){.color = {.float32 = {0, 0, 0, 1}}}
                        : (VkClearValue){.depthStencil = {.depth = 1.0f}}};
  const VkClearRect clear_rect = {.rect = rect, .layerCount = 1};
  vkCmdClearAttachments(command_buffers[frame], 1, &attachment, 1, &clear_rect);
}

void gfx_clear_depth_buffer(void) { clear(VK_IMAGE_ASPECT_DEPTH_BIT); }

void gfx_clear_color_buffer(void) { clear(VK_IMAGE_ASPECT_COLOR_BIT); }

void gfx_enable_scissor_test(void) { scissor_enabled = true; }

void gfx_disable_scissor_test(void) { scissor_enabled = false; }

void gfx_scissor(int x, int y, int width, int height) {
  scissor_rect[0] = x;
  scissor_rect[1] = y;
  scissor_rect[2] = width;
  scissor_rect[3] = height;
}

// A host-visible vertex buffer per handle: simple, and one memory allocation
// each, which sub-allocation should replace before draw counts grow.
uint32_t gfx_gen_buffer(size_t size, const float* const data) {
  uint32_t handle = 0;
  for (uint32_t i = 0; i < vertex_buffer_capacity && handle == 0; i++) {
    if (vertex_buffers[i].buffer == VK_NULL_HANDLE) {
      handle = i + 1;
    }
  }
  if (handle == 0) {
    const uint32_t old_capacity = vertex_buffer_capacity;
    vertex_buffer_capacity = old_capacity ? old_capacity * 2 : 256;
    Vertex_Buffer* const grown =
        realloc(vertex_buffers, sizeof(Vertex_Buffer) * vertex_buffer_capacity);
    if (!grown) {
      fprintf(stderr, "out of memory growing the vertex buffer table\n");
      exit(1);
    }
    vertex_buffers = grown;
    memset(vertex_buffers + old_capacity,
           0,
           sizeof(Vertex_Buffer) * (vertex_buffer_capacity - old_capacity));
    handle = old_capacity + 1;
  }
  Vertex_Buffer* const slot = &vertex_buffers[handle - 1];
  create_host_buffer(size,
                     VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                     data,
                     &slot->buffer,
                     &slot->memory);
  return handle;
}

void gfx_del_buffer(uint32_t buffer) {
  if (buffer == 0) {
    return;
  }
  if (doomed_count[frame] == doomed_capacity[frame]) {
    doomed_capacity[frame] =
        doomed_capacity[frame] ? doomed_capacity[frame] * 2 : 64;
    uint32_t* const grown =
        realloc(doomed[frame], sizeof(uint32_t) * doomed_capacity[frame]);
    if (!grown) {
      fprintf(stderr, "out of memory growing the buffer deletion list\n");
      exit(1);
    }
    doomed[frame] = grown;
  }
  doomed[frame][doomed_count[frame]++] = buffer;
}

uint32_t gfx_gen_faces(int components, int faces, float* data) {
  const uint32_t buffer =
      gfx_gen_buffer(sizeof(float) * 6 * (size_t)components * (size_t)faces,
                     data);
  free(data);
  return buffer;
}

// Binds pipeline with the descriptor set do_mipmapping picks, the viewport
// gfx_viewport set and the current scissor, and pushes the constants.
// Returns false, recording nothing, outside a frame.
static bool bind_pipeline(VkPipeline pipeline) {
  if (!frame_active) {
    return false;
  }
  const VkCommandBuffer command_buffer = command_buffers[frame];
  vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
  vkCmdBindDescriptorSets(command_buffer,
                          VK_PIPELINE_BIND_POINT_GRAPHICS,
                          pipeline_layout,
                          0,
                          1,
                          &descriptor_sets[do_mipmapping ? 1 : 0],
                          0,
                          NULL);
  const bool whole_frame = viewport_rect[2] <= 0 || viewport_rect[3] <= 0;
  const float x = whole_frame ? 0.0f : (float)viewport_rect[0];
  const float bottom = whole_frame ? 0.0f : (float)viewport_rect[1];
  const float width =
      whole_frame ? (float)extent.width : (float)viewport_rect[2];
  const float height =
      whole_frame ? (float)extent.height : (float)viewport_rect[3];
  // A negative height turns Vulkan's y axis upward, as OpenGL's is: the
  // viewport starts at its bottom edge, counted from the top of the frame.
  const VkViewport viewport = {.x = x,
                               .y = (float)extent.height - bottom,
                               .width = width,
                               .height = -height,
                               .minDepth = 0.0f,
                               .maxDepth = 1.0f};
  vkCmdSetViewport(command_buffer, 0, 1, &viewport);
  const VkRect2D scissor = scissor_area();
  vkCmdSetScissor(command_buffer, 0, 1, &scissor);
  vkCmdPushConstants(command_buffer,
                     pipeline_layout,
                     VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                     0,
                     sizeof(Vulkan_Constants),
                     &constants);
  return true;
}

// Draws count vertices from the vertex buffer with handle buffer.
static void draw_buffer(uint32_t buffer, uint32_t count) {
  if (!frame_active || buffer == 0 || count == 0) {
    return;
  }
  const VkCommandBuffer command_buffer = command_buffers[frame];
  const VkDeviceSize offset = 0;
  vkCmdBindVertexBuffers(command_buffer,
                         0,
                         1,
                         &vertex_buffers[buffer - 1].buffer,
                         &offset);
  vkCmdDraw(command_buffer, count, 1, 0, 0);
}

void gfx_setup_render_chunks(
    const float* matrix,
    const PositionAndOrientation* const positionAndOrientation,
    float light) {
  memcpy(constants.matrix, matrix, sizeof(constants.matrix));
  constants.camera[0] = positionAndOrientation->x;
  constants.camera[1] = positionAndOrientation->y;
  constants.camera[2] = positionAndOrientation->z;
  constants.fog_distance = (float)g->render_radius * CHUNK_SIZE;
  constants.timer = time_of_day();
  constants.daylight = light;
  constants.ortho = g->ortho;
  constants.enable_ambient_occlusion = enable_ambient_occlusion;
  bind_pipeline(block_pipeline);
}

void gfx_render_chunk(const Chunk* const chunk) {
  draw_buffer(chunk->buffer, (uint32_t)chunk->faces * VERTICES_PER_FACE);
}

// The draw calls below record nothing yet; each needs its own pipeline
// (tasks/vulkan-renderer.md, step 6).

void gfx_draw_triangles_3d_text(uint32_t buffer, int count) {
  (void)buffer;
  (void)count;
}

void gfx_setup_render_signs(const float* const matrix) { (void)matrix; }

void gfx_render_signs(const Chunk* const chunk) { (void)chunk; }

void gfx_render_sign(const float* const matrix, int x, int y, int z, int face) {
  (void)matrix;
  (void)x;
  (void)y;
  (void)z;
  (void)face;
}

void gfx_setup_render_players(
    const float* const matrix,
    const PositionAndOrientation* const positionAndOrientation) {
  (void)matrix;
  (void)positionAndOrientation;
}

void gfx_render_player(const Player* const other_player) { (void)other_player; }

void gfx_render_sky(uint32_t buffer, const float* const matrix) {
  memcpy(constants.matrix, matrix, sizeof(constants.matrix));
  constants.timer = time_of_day();
  if (bind_pipeline(sky_pipeline)) {
    draw_buffer(buffer, SKY_VERTICES);
  }
}

void gfx_draw_lines(uint32_t buffer, int components, int count) {
  (void)buffer;
  (void)components;
  (void)count;
}

void gfx_render_wireframe(const float* const matrix, int hx, int hy, int hz) {
  (void)matrix;
  (void)hx;
  (void)hy;
  (void)hz;
}

void gfx_render_text(const float* const matrix,
                     int justify,
                     float x,
                     float y,
                     float n,
                     const char* const text) {
  (void)matrix;
  (void)justify;
  (void)x;
  (void)y;
  (void)n;
  (void)text;
}

void gfx_render_item(const float* const matrix) { (void)matrix; }

void gfx_render_plant(uint32_t plant_buffer) { (void)plant_buffer; }

void gfx_render_cube(uint32_t cube_buffer) { (void)cube_buffer; }

void gfx_render_crosshairs(uint32_t crosshair_buffer,
                           const float* const matrix) {
  (void)crosshair_buffer;
  (void)matrix;
}

#endif
