# SRR-PS5 1.0.0

The first release of Sonic Riders for PS5: a native port of
[sonic-riders-recomp](https://github.com/teclilla18/sonic-riders-recomp) by teclilla18, built on your PC from
your own disc.

**Made with AI**: nearly all of the port's code was written by Claude (Anthropic's AI model), directed and
tested on a real PS5 by HopeZEXAL.

## Download

**SRR-PS5-Builder.zip** (Windows 10/11). It contains no game code or data: it makes the PS5 title from your own
Sonic Riders (USA) disc image (a clean `.iso`; convert an `.rvz` in Dolphin first). Unzip it, run
`SRR-PS5-Builder.exe`, pick your disc and press Build, then copy `PPSA48221` to `/data/homebrew/` and `srr-ps5`
to `/data/srr-ps5`. The full steps are in the README.

## In this release

- The whole game, natively on the PS5, at up to 4K.
- A PS5 menu (hold the touchpad) with sonic-riders-recomp's settings.
- Resolution: Auto, 4K, 1440p, 1080p, 720p or the GameCube's original.
- Light bar: character colour, a fixed or custom colour, or off; player colours with several controllers.
- Button remapping.
- Super Sonic's board: Blue Star or Blue Star II, with both trails.
- Dolphin HD texture packs, added with the builder and switched on the Mods page.
- Your own icon, background and logo for the home screen, from the builder.
- A builder that carries on after an interrupted build.

## Known limits

- Sonic Riders (USA), GXEE8P revision 0, as a plain `.iso` only.
- No PS5 trophies, on purpose.
- If something goes wrong, open an issue with `/data/srr-ps5/sonicriders.log` attached.

The title you build contains game code made from your disc: never share it.
