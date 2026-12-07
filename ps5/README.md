# SRR-PS5: building the port

For players: the [README](../README.md) (the Windows builder). This page is for working on the port.

A port of [sonic-riders-recomp](https://github.com/teclilla18/sonic-riders-recomp) (by teclilla18) to the
PlayStation 5, as a homebrew title for a jailbroken console. Everything outside `ps5/`, `tools/ps5_build.py`
and `runtime/src/platform/ps5/` is sonic-riders-recomp, with the port's changes as ordinary commits on top.

**Made with AI.** This port was "vibe-coded": its code was written by Claude (Anthropic's AI model), and
HopeZEXAL directs it and tests every build on a real PS5. It follows HopeZEXAL's
[FRR-PS5](https://github.com/HopeZEXAL/FRR-PS5) (Sonic Free Riders on PS5).

**No game code or data is in this repository or its releases.** The PS5 title is built from the player's own
Sonic Riders (USA, GXEE8P) disc image, on their own PC.

## How it works

The game already runs natively on Android and iOS through the SDL 2 layer (`platform/host`: input, audio,
paths, threads) and the Vulkan renderer (`platform/android/render_vk.c`). The PS5 build is that same
combination, with:

- **RADV linked into the title** ([PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)); there is no Vulkan
  loader, so every function comes through volk from RADV's `vk_icdGetInstanceProcAddr`
  (`runtime/src/platform/ps5/ps5_vk.c`);
- **the screen through `VK_KHR_display`** (VideoOut), as in FRR-PS5, in the mode the menu's Resolution setting
  picks (`ps5_vk.c`);
- **SDL 2 for the PS5** ([ps5-payload-dev/SDL](https://github.com/ps5-payload-dev/SDL)) for the controller and
  audio, no window;
- **files in `/data/srr-ps5`**: `baserom/<image>.iso`, `saves/`, `mods/`, `env.txt`, `sonicriders.log`.

## Building (Linux or WSL host, for now)

1. PS5_Vulkan at `7f492b4c`: `tools/setup-native-dependencies.sh`, `tools/build-radv.sh release`.
2. SDL 2 for the PS5 at `ee4c47dc` (with FRR-PS5's `sdl-ps5-0001-touchpad.patch`), installed to a folder
   with `include/SDL2` and `lib/libSDL2.a`.
3. volk and Vulkan-Headers in `build/ext/volk`, `build/ext/Vulkan-Headers`; `glslc` on `PATH`.
4. The usual first steps from your own disc (docs/BUILDING.md): `tools/extract_iso.py`, `dtk dol split`,
   `tools/recomp/gcrecomp.py`.
5. `python configure.py --target ps5 --ps5-vulkan <PS5_Vulkan> --sdl-ps5 <sdl2-ps5> --imgui <imgui>`, then
   `ninja`. The title is `build/ps5/dist/PPSA48221`.

On the console: copy `PPSA48221` to `/data/homebrew/` (ShadowMountPlus shows it on the home screen) and your
disc image to `/data/srr-ps5/baserom/`. Never share the built title: it contains generated game code.

## The Windows builder

`ps5/builder/app` is the builder (`build.py` does the work, `gui.py` is the window, `texpack.py` adds texture
packs, `art.py` the title pictures). `ps5/builder/make_package.py` puts the Windows package together after a
`ninja` build: the runtime compiled without the generated game code, the payload SDK's headers and libraries,
RADV, SDL, Clang/LLD and Python for Windows, `ps5-native-tool.exe` and `bc7enc.exe`. The package checks
itself for game-derived files.

## Licence

MPL-2.0, as sonic-riders-recomp. The title also contains RADV/Mesa (MIT), PS5_Vulkan, SDL 2 (zlib), volk
(MIT) and Dear ImGui (MIT); their licences go into the title's `licenses/` folder.
