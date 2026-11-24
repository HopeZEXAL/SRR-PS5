/* PS5 Vulkan glue: see ps5_vk.h. */
#define VOLK_IMPLEMENTATION
#include "ps5_vk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"

/* RADV's ICD entry point (linked in from libvulkan_radeon.ps5.a) */
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance instance, const char* name);

void ps5_vk_load(void) {
    static int done;
    if (done) return;
    done = 1;
    volkInitializeCustom((PFN_vkGetInstanceProcAddr)vk_icdGetInstanceProcAddr);
    rt_log("[ps5] Vulkan: RADV linked in (volk %u)", volkGetInstanceVersion());
}

unsigned ps5_vk_instance_extensions(const char** out, unsigned max) {
    unsigned n = 0;
    if (n < max) out[n++] = VK_KHR_SURFACE_EXTENSION_NAME;
    if (n < max) out[n++] = VK_KHR_DISPLAY_EXTENSION_NAME;
    return n;
}

int ps5_vk_create_surface(VkInstance inst, VkPhysicalDevice pd, VkSurfaceKHR* surf, int* w, int* h) {
    uint32_t want_w = 1920, want_h = 1080;
    const char* m = getenv("SR_PS5_MODE");
    if (m) sscanf(m, "%ux%u", &want_w, &want_h);

    uint32_t nd = 1;
    VkDisplayPropertiesKHR dp;
    memset(&dp, 0, sizeof dp);
    VkResult r = vkGetPhysicalDeviceDisplayPropertiesKHR(pd, &nd, &dp);
    if ((r != VK_SUCCESS && r != VK_INCOMPLETE) || !nd) {
        rt_log("[ps5] no display (vkGetPhysicalDeviceDisplayPropertiesKHR %d)", r);
        return 0;
    }
    uint32_t nm = 0;
    vkGetDisplayModePropertiesKHR(pd, dp.display, &nm, NULL);
    if (!nm) {
        rt_log("[ps5] the display reports no modes");
        return 0;
    }
    VkDisplayModePropertiesKHR* modes = calloc(nm, sizeof *modes);
    vkGetDisplayModePropertiesKHR(pd, dp.display, &nm, modes);
    const VkDisplayModePropertiesKHR* mode = NULL;
    for (uint32_t i = 0; i < nm; i++) {
        const VkExtent2D* e = &modes[i].parameters.visibleRegion;
        rt_log("[ps5] display mode %u: %ux%u @ %u.%03u Hz", i, e->width, e->height,
               modes[i].parameters.refreshRate / 1000, modes[i].parameters.refreshRate % 1000);
        if (!mode && e->width == want_w && e->height == want_h) mode = &modes[i];
    }
    if (!mode) mode = &modes[0];

    VkDisplaySurfaceCreateInfoKHR ci;
    memset(&ci, 0, sizeof ci);
    ci.sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR;
    ci.displayMode = mode->displayMode;
    ci.planeIndex = 0;
    ci.transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    ci.globalAlpha = 1.0f;
    ci.alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR;
    ci.imageExtent = mode->parameters.visibleRegion;
    r = vkCreateDisplayPlaneSurfaceKHR(inst, &ci, NULL, surf);
    *w = (int)ci.imageExtent.width;
    *h = (int)ci.imageExtent.height;
    free(modes);
    if (r != VK_SUCCESS) {
        rt_log("[ps5] vkCreateDisplayPlaneSurfaceKHR failed (%d)", r);
        *surf = VK_NULL_HANDLE;
        return 0;
    }
    rt_log("[ps5] screen %dx%d through VK_KHR_display", *w, *h);
    return 1;
}
