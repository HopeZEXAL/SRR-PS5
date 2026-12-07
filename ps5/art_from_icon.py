#!/usr/bin/env python3
"""The title's pictures from a square picture (ps5/art/icon.png, HopeZEXAL's own art, kept out of git):
icon0.png (512x512), the picture scaled down, and the background the picture enlarged, blurred and darkened
behind the picture itself, as the PS5 shows it: pic0.dds and pic1.dds, 3840x2160 BC7 (bc7.py), the same picture
in both, as the Free Riders port's title has them (a PNG there is not shown). With --preview, also that
background as a 1920x1080 PNG (the Windows builder's window shows it).

  art_from_icon.py ICON OUT_DIR [--preview PNG]"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image, ImageEnhance, ImageFilter  # noqa: E402

import bc7  # noqa: E402

W, H = 3840, 2160


def background(square):
    bg = square.resize((W, W), Image.LANCZOS).crop((0, (W - H) // 2, W, (W + H) // 2))
    bg = ImageEnhance.Brightness(bg.filter(ImageFilter.GaussianBlur(56))).enhance(0.55)
    side = 1800  # as the 1920x1080 version had it: 900 px of 1080
    bg.paste(square.resize((side, side), Image.LANCZOS), ((W - side) // 2, (H - side) // 2))
    return bg


def main():
    args = sys.argv[1:]
    preview = None
    if '--preview' in args:
        i = args.index('--preview')
        preview = args[i + 1]
        del args[i:i + 2]
    src, out = args
    os.makedirs(out, exist_ok=True)
    im = Image.open(src).convert("RGB")
    s = min(im.size)
    im = im.crop(((im.width - s) // 2, (im.height - s) // 2, (im.width + s) // 2, (im.height + s) // 2))
    im.resize((512, 512), Image.LANCZOS).save(os.path.join(out, "icon0.png"), optimize=True)
    bg = background(im)
    bc7.save(bg, os.path.join(out, "pic0.dds"))
    bc7.save(bg, os.path.join(out, "pic1.dds"))
    if preview:
        bg.resize((1920, 1080), Image.LANCZOS).save(preview, optimize=True)


main()
