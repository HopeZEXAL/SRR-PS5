# SRR-PS5: Sonic Riders for PS5

A native PS5 port of [sonic-riders-recomp](https://github.com/teclilla18/sonic-riders-recomp) by teclilla18,
the static recompilation of Sonic Riders (GameCube). It runs as a homebrew title on a jailbroken PS5: no
emulator, at up to 4K.

> **Made with AI.** This port was "vibe-coded": nearly all of its code was written by Claude (Anthropic's AI
> model). HopeZEXAL directed it and tested every build on a real PS5. It follows HopeZEXAL's
> [FRR-PS5](https://github.com/HopeZEXAL/FRR-PS5) (Sonic Free Riders on PS5).

**No game code or data is in this repository or its releases.** The Windows builder makes the PS5 title on
your PC, from your own Sonic Riders (USA) disc image.

sonic-riders-recomp's own README, with everything about the game, Riders Plus and the other platforms, is
[README.recomp.md](README.recomp.md).

## What you need

- A jailbroken PS5 with FTP access and [ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus) (it puts
  homebrew titles on the home screen).
- A Windows 10 or 11 PC, with about 5 GB free.
- Your own Sonic Riders (USA) disc image: a clean 1:1 `.iso` of GXEE8P revision 0 (Redump: "Sonic Riders (USA)
  (En,Ja,Fr,De,Es,It)"). An `.rvz`, `.wia`, `.gcz` or `.ciso` must be converted to `.iso` in Dolphin first
  (right-click the game, "Convert File...", format ISO).

## Install

1. Download **SRR-PS5-Builder.zip** from [Releases](../../releases) and unzip the whole folder (not into
   Program Files).
2. Run `SRR-PS5-Builder.exe` (if SmartScreen warns about an unknown publisher: "More info", "Run anyway"). Pick
   your disc image and an output folder, and press **Build**. The first build takes about 5 to 20 minutes.
3. Copy the output's `PPSA48221` folder to `/data/homebrew/` on the PS5, and its `srr-ps5` folder to
   `/data/srr-ps5` (your disc image is in its `baserom` folder; the game reads it from there).
4. Start **Sonic Riders (PS5)** from the home screen. Hold the touchpad button for the menu.

To update, build again with the new builder and copy just the new `PPSA48221`: your `srr-ps5` folder (saves,
settings, mods, the disc image) stays as it is. Untick "Also copy the disc image" to skip the 1.4 GB copy.

**The title you build contains game code made from your disc: never share it**, and never share your disc
image.

## What the PS5 version adds

- **A PS5 menu** (hold the touchpad), in the style of the PC launcher, with sonic-riders-recomp's settings.
- **Resolution**: Auto, 4K, 1440p, 1080p, 720p, or Original (the GameCube's own resolution, for the authentic look), each
  drawn at the size it names.
- **Light bar**: your character's colour, a fixed colour, your own colour, or off; with several controllers,
  player 1 blue, 2 yellow, 3 red, 4 green.
- **Button remapping** for the DualSense.
- **Super Sonic's board**: the Chaos Emerald gear can carry the Blue Star II (with both of its trails) instead
  of the Blue Star.
- **Texture packs**: Dolphin HD packs, added with the builder's "Add texture pack..." button, turned on and off
  on the menu's Mods page.
- **Your own title pictures**: the builder can make the home screen's icon, background and logo from your own
  images.
- **A builder that picks up where it stopped**: if a build is interrupted, press Build again.

## Known limits

- Only Sonic Riders (USA), GXEE8P revision 0, as a plain `.iso`.
- Real PS5 trophies are not supported, on purpose.
- Tested by one person on one console: if something goes wrong, open an issue with `/data/srr-ps5/sonicriders.log`
  attached (`sonicriders.prev.log` is the run before).

## Files on the console

Everything the game keeps is in `/data/srr-ps5`: `baserom/` (your disc image), `saves/` (the memory card),
`mods/` (texture packs and other mods), `saves/settings.ini` and `saves/controls.ini` (the menu's settings),
`env.txt` (advanced options, `NAME=VALUE` lines) and
`sonicriders.log`.

## Building from source

The Windows builder is the way to play. To work on the port itself, see [ps5/README.md](ps5/README.md): the
PS5 build runs on a Linux or WSL host, and `ps5/builder/make_package.py` puts the Windows builder together.

## Credits

- **[sonic-riders-recomp](https://github.com/teclilla18/sonic-riders-recomp)**: teclilla18 and contributors.
  This port is their game, recompiled for one more platform; their own credits are in
  [README.recomp.md](README.recomp.md#credits).
- **[PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)**, PS5_Mesa and PS5_PayloadSDK by Mihawk-99, on
  [ps5-payload-dev](https://github.com/ps5-payload-dev)'s SDK by John Törnblom: RADV on the PS5, the title
  converter and signer, the toolchain.
- **SDL 2** (Sam Lantinga and contributors), with its PS5 port by John Törnblom.
- **[ShadowMountPlus](https://github.com/drakmor/ShadowMountPlus)** (drakmor), which puts the title on the home
  screen.
- The builder: LLVM/Clang, Python (python-build-standalone), Pillow, bc7enc (Richard Geldreich, Jr.) and
  llvm-mingw.
- Title icon: HopeZEXAL.

The full list, with every licence, is in the builder's `CREDITS.txt` and `licenses` folder, and in each
title's `licenses` folder.

## Legal

A fan project, **not affiliated with, endorsed or sponsored by SEGA or Sony**. "Sonic Riders" and
"PlayStation" are trademarks of their owners, used only to describe what this works with. Sonic Riders is
© SEGA.

Licensed under the [Mozilla Public License 2.0](LICENSE), as sonic-riders-recomp.
