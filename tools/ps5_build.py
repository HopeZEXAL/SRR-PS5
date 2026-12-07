"""PS5 target for configure.py (SRR-PS5): the same runtime as Android/iOS (the desktop's SDL 2 layer for
input, audio, paths and threads; platform/android/render_vk.c for the picture) plus platform/ps5 (the
VK_KHR_display screen, RADV linked in through volk), compiled with PS5_Vulkan's prospero-clang18 and linked
into a homebrew title by ps5/link_title.sh.

Dependencies (the revisions FRR-PS5 uses; ps5/README.md):
  --ps5-vulkan DIR   PS5_Vulkan (mihawk-99) after tools/setup-native-dependencies.sh and
                     tools/build-radv.sh release (.deps/native/ps5-payload-sdk, radv-release)
  --sdl-ps5 DIR      SDL 2 built for the PS5 (ps5-payload-dev/SDL): include/SDL2, lib/libSDL2.a
  --volk DIR         volk (zeux/volk): volk.h, volk.c is not needed (ps5_vk.c defines VOLK_IMPLEMENTATION)
  --vulkan-headers DIR  Khronos Vulkan-Headers (include/vulkan/vulkan_core.h)
  --glslc PATH       shaderc's glslc (SPIR-V for render_vk.c; RADV takes SPIR-V as on Android)
"""
import os
import shutil
import sys


def add_args(ap):
    ap.add_argument("--ps5-vulkan", default=os.environ.get("PS5_VULKAN", ""), help="ps5: PS5_Vulkan checkout (RADV + payload SDK built)")
    ap.add_argument("--sdl-ps5", default=os.environ.get("SDL_PS5", ""), help="ps5: SDL 2 built for the PS5 (include/SDL2, lib/libSDL2.a)")
    ap.add_argument("--volk", default="", help="ps5: volk source folder (volk.h)")
    ap.add_argument("--vulkan-headers", default="", help="ps5: Vulkan-Headers folder (include/vulkan)")
    ap.add_argument("--glslc", default="", help="ps5: glslc (shaderc) for the SPIR-V shaders")


class Tools:
    def __init__(self, args, root):
        def need(path, what, flag):
            if not path or not os.path.exists(path):
                sys.exit("ps5: %s not found (%s)" % (what, flag))
            return os.path.abspath(path).replace("\\", "/")

        self.vk = need(args.ps5_vulkan, "PS5_Vulkan", "--ps5-vulkan DIR")
        self.sdk = need(os.path.join(self.vk, ".deps/native/ps5-payload-sdk"), "the payload SDK in PS5_Vulkan/.deps "
                        "(run its tools/setup-native-dependencies.sh)", "--ps5-vulkan")
        self.radv = need(os.path.join(self.vk, ".deps/native/radv-release/lib/libvulkan_radeon.ps5.a"),
                         "the RADV release archive (PS5_Vulkan tools/build-radv.sh release)", "--ps5-vulkan")
        self.sdl = need(args.sdl_ps5, "SDL 2 for the PS5", "--sdl-ps5 DIR")
        volk = args.volk or os.path.join(root, "build/ext/volk")
        self.volk = need(os.path.join(volk, "volk.h"), "volk.h", "--volk DIR")
        self.volk = os.path.dirname(self.volk)
        vh = args.vulkan_headers or os.path.join(root, "build/ext/Vulkan-Headers")
        need(os.path.join(vh, "include/vulkan/vulkan_core.h"), "Vulkan-Headers", "--vulkan-headers DIR")
        self.vkh = os.path.abspath(vh).replace("\\", "/")  # the Vulkan-Headers folder (inc adds /include)
        self.glslc = args.glslc or shutil.which("glslc") or ""
        if not self.glslc:
            sys.exit("ps5: glslc not found (--glslc PATH, from shaderc or the Vulkan SDK)")
        self.glslc = self.glslc.replace("\\", "/")

    def cc(self):
        return "env PS5_PAYLOAD_SDK=%s sh %s/tooling/prospero-clang18" % (self.sdk, self.vk)

    def inc(self, base):
        return ("%s -Iruntime/src/platform/ps5 -I%s -I%s/include -I%s/include/SDL2 -DSR_PS5 -DSDL_MAIN_HANDLED "
                "-DVK_NO_PROTOTYPES -D_BSD_SOURCE -include runtime/src/platform/ps5/ps5_compat.h -pthread -ffunction-sections -fdata-sections"
                % (base, self.volk, self.vkh, self.sdl))


def add_link(n, t, objs, out, root):
    """the title folder build/ps5/dist/<title id> (eboot.bin, sce_sys, sce_module) from the objects"""
    rsp = out + "/objects.rsp"
    n.rule("ps5title", "env PS5_VULKAN=%s SDL_PS5=%s bash ps5/link_title.sh $out_dir $rspfile" % (t.vk, t.sdl),
           rspfile="$rspfile", rspfile_content="$in",
           description="PS5 TITLE $out_dir", pool="console")
    stamp = out + "/title.stamp"
    n.build(stamp, "ps5title", objs, implicit=["ps5/link_title.sh", "ps5/param.json", "ps5/README.txt", "ps5/make_art.py",
                                         "ps5/art_from_icon.py", "ps5/bc7.py"] + (["ps5/art/icon.png"] if os.path.exists("ps5/art/icon.png") else []),
            variables={"rspfile": rsp, "out_dir": out})
    return stamp
