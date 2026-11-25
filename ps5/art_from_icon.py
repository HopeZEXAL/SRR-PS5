#!/usr/bin/env python3
"""The title's icon0.png (512x512) and pic0.png (1920x1080) from a square picture (ps5/art/icon.png, HopeZEXAL's
own art, kept out of git): the icon scaled down, and the background the picture enlarged, blurred and darkened
behind the icon itself.

  art_from_icon.py ICON OUT_DIR"""
import os
import sys

from PIL import Image, ImageEnhance, ImageFilter


def main():
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    im = Image.open(src).convert("RGB")
    s = min(im.size)
    im = im.crop(((im.width - s) // 2, (im.height - s) // 2, (im.width + s) // 2, (im.height + s) // 2))
    im.resize((512, 512), Image.LANCZOS).save(os.path.join(out, "icon0.png"), optimize=True)
    bg = im.resize((1920, 1920), Image.LANCZOS).crop((0, 420, 1920, 1500))
    bg = ImageEnhance.Brightness(bg.filter(ImageFilter.GaussianBlur(28))).enhance(0.55)
    fg = im.resize((900, 900), Image.LANCZOS)
    bg.paste(fg, ((1920 - 900) // 2, (1080 - 900) // 2))
    bg.save(os.path.join(out, "pic0.png"), optimize=True)


main()
