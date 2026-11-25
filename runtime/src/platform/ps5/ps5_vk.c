/* PS5 Vulkan glue: see ps5_vk.h. */
#define VOLK_IMPLEMENTATION
#include "ps5_vk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"
#include "settings.h"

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

static int g_made_for = -1;  /* the tv_res setting the current surface was made for */
static int g_cur_w, g_cur_h;

static int mode_of(int setting) { return setting >= 4 ? 0 : setting; }
int ps5_vk_mode_changed(void) { return g_made_for >= 0 && mode_of(g_made_for) != mode_of(g_settings.tv_res); }
void ps5_vk_mode_size(int* w, int* h) { *w = g_cur_w; *h = g_cur_h; }

/* the mode for the TV output setting: Auto = the largest the TV offers; the nearest to 60 Hz of each size */
static const VkDisplayModePropertiesKHR* mode_pick(const VkDisplayModePropertiesKHR* modes, uint32_t nm,
                                                   uint32_t want_w, uint32_t want_h) {
    const VkDisplayModePropertiesKHR* best = NULL;
    for (uint32_t i = 0; i < nm; i++) {
        const VkDisplayModeParametersKHR* p = &modes[i].parameters;
        if (want_w && (p->visibleRegion.width != want_w || p->visibleRegion.height != want_h)) continue;
        if (!best) { best = &modes[i]; continue; }
        const VkDisplayModeParametersKHR* q = &best->parameters;
        uint64_t a = (uint64_t)p->visibleRegion.width * p->visibleRegion.height;
        uint64_t b = (uint64_t)q->visibleRegion.width * q->visibleRegion.height;
        int da = abs((int)p->refreshRate - 60000), db = abs((int)q->refreshRate - 60000);
        if (a > b || (a == b && da < db)) best = &modes[i];
    }
    return best;
}

int ps5_vk_create_surface(VkInstance inst, VkPhysicalDevice pd, VkSurfaceKHR* surf, int* w, int* h) {
    /* Auto, 4K, 1440p, 1080p; 720p and Original are enlarged to the largest mode */
    static const uint32_t k_sizes[6][2] = {{0, 0}, {3840, 2160}, {2560, 1440}, {1920, 1080}, {0, 0}, {0, 0}};
    int setting = g_settings.tv_res >= 0 && g_settings.tv_res < 6 ? g_settings.tv_res : 0;
    uint32_t want_w = k_sizes[setting][0], want_h = k_sizes[setting][1];
    const char* m = getenv("SR_PS5_MODE");  /* test: WxH */
    if (m) sscanf(m, "%ux%u", &want_w, &want_h);
    g_made_for = g_settings.tv_res;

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
    static int listed;
    for (uint32_t i = 0; i < nm && !listed; i++) {
        const VkExtent2D* e = &modes[i].parameters.visibleRegion;
        rt_log("[ps5] display mode %u: %ux%u @ %u.%03u Hz", i, e->width, e->height,
               modes[i].parameters.refreshRate / 1000, modes[i].parameters.refreshRate % 1000);
    }
    listed = 1;
    const VkDisplayModePropertiesKHR* mode = mode_pick(modes, nm, want_w, want_h);
    if (!mode) {
        rt_log("[ps5] the TV offers no %ux%u mode: using its largest", want_w, want_h);
        mode = mode_pick(modes, nm, 0, 0);
    }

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
    g_cur_w = *w;
    g_cur_h = *h;
    rt_log("[ps5] screen %dx%d through VK_KHR_display", *w, *h);
    return 1;
}
