/* SRR-PS5 probe (title PPSA48222): checks the PS5 side of the port without any game files.
 *   - Vulkan: RADV linked in, through ps5_vk.c (the same code the game uses), a VK_KHR_display swapchain;
 *     the screen slowly cycles through colours;
 *   - controller: SDL 2's game controller (buttons logged);
 *   - audio: a 440 Hz tone through SDL 2 while you hold Circle.
 * Log: /data/srr-ps5/probe.log. Leaves after 60 s, or with Options. */
#include <SDL.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "ps5_vk.h"

static FILE* g_log;
void rt_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log ? g_log : stderr, fmt, ap);
    va_end(ap);
    fputc('\n', g_log ? g_log : stderr);
    if (g_log) fflush(g_log);
}
static void fail(const char* what, VkResult r) {
    rt_log("FAIL: %s (%d)", what, r);
    if (g_log) fclose(g_log);
    exit(1);
}
#define VKC(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) fail(#x, r_); } while (0)

static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static volatile int g_tone;
static void audio_cb(void* u, Uint8* stream, int len) {
    static double ph;
    (void)u;
    int16_t* s = (int16_t*)stream;
    for (int i = 0; i < len / 4; i++) {
        int16_t v = g_tone ? (int16_t)(sin(ph) * 6000) : 0;
        ph += 2 * M_PI * 440 / 48000;
        if (ph > 2 * M_PI) ph -= 2 * M_PI;
        s[2 * i] = s[2 * i + 1] = v;
    }
}

int main(void) {
    mkdir("/data/srr-ps5", 0777);
    g_log = fopen("/data/srr-ps5/probe.log", "w");
    rt_log("SRR-PS5 probe start");

    if (SDL_Init(SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) rt_log("SDL_Init: %s", SDL_GetError());
    SDL_AudioSpec want = {0}, have;
    want.freq = 48000;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_cb;
    SDL_AudioDeviceID ad = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    rt_log("audio: %s", ad ? "open" : SDL_GetError());
    if (ad) SDL_PauseAudioDevice(ad, 0);
    SDL_GameController* pad = NULL;
    for (int i = 0; i < SDL_NumJoysticks() && !pad; i++)
        if (SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);
    rt_log("controllers: %d joystick(s), %s", SDL_NumJoysticks(), pad ? SDL_GameControllerName(pad) : "no game controller yet");

    ps5_vk_load();
    const char* ie[4];
    unsigned nie = ps5_vk_instance_extensions(ie, 4);
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "srr-ps5-probe", 1, "srr-ps5", 1, VK_API_VERSION_1_1};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, NULL, 0, &app, 0, NULL, nie, ie};
    VkInstance inst;
    VKC(vkCreateInstance(&ici, NULL, &inst));
    volkLoadInstance(inst);
    uint32_t npd = 1;
    VkPhysicalDevice pd;
    VkResult er = vkEnumeratePhysicalDevices(inst, &npd, &pd);
    if ((er != VK_SUCCESS && er != VK_INCOMPLETE) || !npd) fail("no GPU", er);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd, &props);
    rt_log("GPU: %s, Vulkan %u.%u.%u", props.deviceName, VK_API_VERSION_MAJOR(props.apiVersion),
           VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion));

    VkSurfaceKHR surf;
    int w, h;
    if (!ps5_vk_create_surface(inst, pd, &surf, &w, &h)) fail("display surface", VK_ERROR_INITIALIZATION_FAILED);

    uint32_t nq = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, NULL);
    VkQueueFamilyProperties qf[16];
    if (nq > 16) nq = 16;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, qf);
    uint32_t qfi = UINT32_MAX;
    for (uint32_t i = 0; i < nq && qfi == UINT32_MAX; i++) {
        VkBool32 pres = 0;
        vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, surf, &pres);
        if ((qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && pres) qfi = i;
    }
    if (qfi == UINT32_MAX) fail("no graphics queue that can present", VK_ERROR_FEATURE_NOT_PRESENT);
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, qfi, 1, &prio};
    const char* dext[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, NULL, 0, 1, &qci, 0, NULL, 1, dext, NULL};
    VkDevice dev;
    VKC(vkCreateDevice(pd, &dci, NULL, &dev));
    VkQueue q;
    vkGetDeviceQueue(dev, qfi, 0, &q);

    VkSurfaceCapabilitiesKHR caps;
    VKC(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surf, &caps));
    uint32_t nf = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surf, &nf, NULL);
    VkSurfaceFormatKHR fmts[32];
    if (nf > 32) nf = 32;
    vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surf, &nf, fmts);
    VkExtent2D ext = caps.currentExtent.width != UINT32_MAX ? caps.currentExtent : (VkExtent2D){(uint32_t)w, (uint32_t)h};
    uint32_t nimg = caps.minImageCount + 1;
    if (caps.maxImageCount && nimg > caps.maxImageCount) nimg = caps.maxImageCount;
    VkSwapchainCreateInfoKHR sci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    sci.surface = surf;
    sci.minImageCount = nimg;
    sci.imageFormat = fmts[0].format;
    sci.imageColorSpace = fmts[0].colorSpace;
    sci.imageExtent = ext;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    sci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    sci.clipped = VK_TRUE;
    VkSwapchainKHR sw;
    VKC(vkCreateSwapchainKHR(dev, &sci, NULL, &sw));
    VkImage imgs[8];
    nimg = 8;
    VKC(vkGetSwapchainImagesKHR(dev, sw, &nimg, imgs));
    rt_log("swapchain: %u images %ux%u, format %d", nimg, ext.width, ext.height, sci.imageFormat);

    VkCommandPoolCreateInfo pci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL,
                                   VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qfi};
    VkCommandPool pool;
    VKC(vkCreateCommandPool(dev, &pci, NULL, &pool));
    VkCommandBuffer cb;
    VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VKC(vkAllocateCommandBuffers(dev, &cai, &cb));
    VkSemaphoreCreateInfo semi = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore acq, done;
    VKC(vkCreateSemaphore(dev, &semi, NULL, &acq));
    VKC(vkCreateSemaphore(dev, &semi, NULL, &done));
    VkFenceCreateInfo fci = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, VK_FENCE_CREATE_SIGNALED_BIT};
    VkFence fence;
    VKC(vkCreateFence(dev, &fci, NULL, &fence));

    double t0 = now_s(), last_report = t0;
    unsigned frames = 0, frames_since = 0;
    for (;;) {
        SDL_Event e;
        int quit = 0;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) {
                pad = SDL_GameControllerOpen(e.cdevice.which);
                rt_log("controller connected: %s", pad ? SDL_GameControllerName(pad) : SDL_GetError());
            } else if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                rt_log("button %s", SDL_GameControllerGetStringForButton((SDL_GameControllerButton)e.cbutton.button));
                if (e.cbutton.button == SDL_CONTROLLER_BUTTON_START) quit = 1;
            } else if (e.type == SDL_QUIT) {
                quit = 1;
            }
        }
        g_tone = pad && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B);
        double t = now_s() - t0;
        if (quit || t > 60) break;

        VKC(vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX));
        VKC(vkResetFences(dev, 1, &fence));
        uint32_t idx;
        VkResult ar = vkAcquireNextImageKHR(dev, sw, UINT64_MAX, acq, VK_NULL_HANDLE, &idx);
        if (ar != VK_SUCCESS && ar != VK_SUBOPTIMAL_KHR) fail("vkAcquireNextImageKHR", ar);
        VKC(vkResetCommandBuffer(cb, 0));
        VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        VKC(vkBeginCommandBuffer(cb, &bi));
        VkImageSubresourceRange rng = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                                  VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                  VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, imgs[idx], rng};
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        VkClearColorValue c = {{(float)(0.5 + 0.5 * sin(t)), (float)(0.5 + 0.5 * sin(t + 2.1)), (float)(0.5 + 0.5 * sin(t + 4.2)), 1}};
        vkCmdClearColorImage(cb, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &c, 1, &rng);
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = 0;
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &b);
        VKC(vkEndCommandBuffer(cb));
        VkPipelineStageFlags ws = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, NULL, 1, &acq, &ws, 1, &cb, 1, &done};
        VKC(vkQueueSubmit(q, 1, &si, fence));
        VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, NULL, 1, &done, 1, &sw, &idx, NULL};
        VkResult pr = vkQueuePresentKHR(q, &pi);
        if (pr != VK_SUCCESS && pr != VK_SUBOPTIMAL_KHR) fail("vkQueuePresentKHR", pr);
        frames++;
        frames_since++;
        double n = now_s();
        if (n - last_report >= 5) {
            rt_log("%.0f s: %.1f frames per second", n - t0, frames_since / (n - last_report));
            frames_since = 0;
            last_report = n;
        }
    }
    vkDeviceWaitIdle(dev);
    rt_log("PASS: %u frames in %.1f s", frames, now_s() - t0);
    if (g_log) fclose(g_log);
    return 0;
}
