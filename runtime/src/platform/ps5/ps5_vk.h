/* PS5 Vulkan glue for the Vulkan renderer (platform/android/render_vk.c, built with SR_PS5).
 *
 * The PS5 has no windows and no Vulkan loader: RADV (PS5_Vulkan) is linked into the title, its ICD entry
 * point is the instance's vkGetInstanceProcAddr (volk loads every function from it), and the picture goes to
 * the TV through VK_KHR_display (VideoOut). Same approach as FRR-PS5's Plume patch
 * (ps5/patches/plume-0001-ps5-present-through-vk-khr-display.patch). */
#pragma once
#include "volk.h"

#ifdef __cplusplus
extern "C" {
#endif

/* volk from RADV's ICD entry point; call before any other vk* function */
void ps5_vk_load(void);
/* the instance extensions a display swapchain needs (VK_KHR_surface, VK_KHR_display); returns the count */
unsigned ps5_vk_instance_extensions(const char** out, unsigned max);
/* the first display, plane 0, in the mode SR_PS5_MODE=WxH asks for (default 1920x1080, else the first);
 * w and h get the mode's size. 0 on failure (logged). */
int ps5_vk_create_surface(VkInstance inst, VkPhysicalDevice pd, VkSurfaceKHR* surf, int* w, int* h);

#ifdef __cplusplus
}
#endif
