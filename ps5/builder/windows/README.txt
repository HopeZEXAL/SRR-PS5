SRR-PS5 Builder (Windows) - Sonic Riders for PS5
================================================

Makes the PS5 homebrew title and its data folder from your own Sonic Riders
(USA) GameCube disc image. Nothing from the game is in this builder: the game
code is recompiled on your PC from your disc, and the game reads your disc
image on the console.

1. Unzip this whole folder somewhere with about 5 GB free (not inside
   Program Files). Keep the folders beside SRR-PS5-Builder.exe.
2. Run SRR-PS5-Builder.exe. If Windows SmartScreen warns about an unknown
   publisher, choose "More info" then "Run anyway".
3. Pick your disc image and an output folder, and press Build. The first
   build takes about 5 to 20 minutes, depending on your PC.
4. When it finishes, the output folder has:
     PPSA48221   copy it to /data/homebrew/ on the console (it shows up on
                 the home screen with ShadowMountPlus)
     srr-ps5     copy it to /data/srr-ps5 on the console (your disc image is
                 in its baserom folder; saves, mods and settings go there too)
   Then start "Sonic Riders (PS5)". Hold the touchpad button for the menu.

The disc image must be a clean 1:1 dump of Sonic Riders (USA), GXEE8P
revision 0 (Redump: "Sonic Riders (USA) (En,Ja,Fr,De,Es,It)"), as a .iso.
Got an .rvz (or .wia / .gcz / .ciso)? Convert it in Dolphin first: right-click
the game, "Convert File...", format ISO. Trimmed or modified images do not
work.

Title pictures (optional): the builder can use your own images for the
title's icon, background and logo. Press Choose..., crop the image (for the
logo, also place it on the background), or press Default / None to use the
builder's own. Your choices are remembered for the next build.

If a build stops (or you close the builder), press Build again: it carries
on from where it stopped instead of starting over. Tick "Start over" to
begin again from the start.

Texture packs (optional): HD packs made for Dolphin work. Download one, then
press "Add texture pack..." and pick the .zip, .7z or .rar (or an unpacked
folder). It goes into srr-ps5\mods; copy that to the console too. Packs are
turned on or off in the game's Mods page.

If a build stops, srr-build.log in the output folder says why; attach it
when reporting a problem.

The title you build contains game code made from your disc: do not share it.

This PS5 port was made with AI ("vibe-coded"): nearly all of its code was
written by Claude (Anthropic's AI model), directed and tested on a real PS5
by HopeZEXAL.

SRR-PS5 is a port of sonic-riders-recomp by teclilla18
(https://github.com/teclilla18/sonic-riders-recomp) to the PS5, using
PS5_Vulkan by Mihawk-99 and the PS5 payload SDK by John Törnblom. Everyone
whose work is in it, and their licences: CREDITS.txt and licenses\.
Sonic Riders is (c) SEGA. This project is not affiliated with SEGA or Sony.
