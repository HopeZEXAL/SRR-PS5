SRR-PS5 probe (PPSA48222) - no game files needed

What it checks: the PS5 graphics driver (RADV) and the screen code the game will use,
the controller, and sound.

Install (same as FRR-PS5):
  1. Copy the PPSA48222 folder to /data/homebrew/ on the PS5 (FTP).
  2. Start it from the home screen (ShadowMountPlus shows it).

What you should see and hear:
  - the screen slowly fading through colours
  - hold Circle: a beep
  - press Options (or wait 60 seconds): it closes

Then send back /data/srr-ps5/probe.log (FTP). The last line should start with PASS.
