# Super Sonic on Blue Star II (a mod for sonic-riders-recomp)

A mod for the official [sonic-riders-recomp](https://github.com/teclilla18/sonic-riders-recomp) (PC, PS5 and the
other versions with mods): the Chaos Emerald gear's rider (Super Sonic) rides **Blue Star II** instead of the Blue
Star, with Blue Star II's two trails. Looks only: the gear's stats are unchanged. It started as an option of
SRR-PS5.

The mod is made on your PC from your own disc by **SuperSonic-BlueStarII-ModMaker.exe**: nothing of the game is in
the program or in this repository.

## Making the mod

1. Drag your Sonic Riders (USA) disc image (a plain `.iso` of GXEE8P revision 0; an `.rvz` is converted to `.iso`
   in Dolphin first) onto `SuperSonic-BlueStarII-ModMaker.exe`. A folder of the disc's files (Dolphin: Extract
   Entire Disc) works too.
2. It writes the folder **Super Sonic Blue Star II** beside itself.
3. Copy that folder into the game's `mods` folder: on PC the `mods` folder beside the game, on PS5
   `/data/homebrew/PPSA99280/mods`.
4. Start the game, pick Sonic with the Chaos Emerald gear. The in-game Mods page turns the mod off.

The mod holds the rider's packs `PP18` / `PP18M` with Blue Star II's board (model and texture, from Sonic's Blue Star
II packs `PS07` / `PS07M`) and, in `mod.ini`, `[memory]` writes that give the Chaos Emerald gear Blue Star II's trail
block. Because of those writes, the official port pauses its achievements and marks time-trial runs as modded while
the mod is on.

**Don't share the folder it makes**: it is made from your disc. Share the mod maker.

## Building the mod maker

One C file, no libraries: `x86_64-w64-mingw32-clang -O2 -static -o SuperSonic-BlueStarII-ModMaker.exe bs2mod.c`
(llvm-mingw), or `cc -O2 -o bs2mod bs2mod.c` on Linux / Mac.

By HopeZEXAL, made with AI (code by Claude, Anthropic's AI model). The pack and model work is SRR-PS5's
`runtime/src/board_swap.c`. MPL-2.0. Sonic Riders is © SEGA; not affiliated with SEGA.
