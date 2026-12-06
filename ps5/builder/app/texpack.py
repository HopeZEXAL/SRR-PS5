#!/usr/bin/env python3
"""SRR-PS5 builder: adds a Dolphin texture pack to the console's data folder.

  texpack.py PACK SRR_PS5_FOLDER

PACK is the pack the player downloaded: a .zip, .7z or .rar (unpacked with Windows' own tar.exe, which reads
all three), or a folder. Its GXEE8P folder (Dolphin's Load/Textures/GXEE8P) becomes
SRR_PS5_FOLDER/mods/<name>/textures, with a mod.ini, the way the PC launcher's "Add texture pack" does it
(launcher/launcher.cpp texpack_install). The game reads it from /data/srr-ps5/mods on the console; packs are
turned on or off on the in-game Mods page. Prints one line: "OK <folder> <textures>" or "ERROR <reason>".
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zipfile

WINDOWS = os.name == 'nt'


def find_game_dir(root, depth=0, other=None):
    """the folder named GXEE8P (any depth, any case); other[0]: a game-ID-like folder of another game"""
    if depth > 6:
        return None
    try:
        subs = sorted(p for p in root.iterdir() if p.is_dir())
    except OSError:
        return None
    for p in subs:
        if p.name.upper() == 'GXEE8P':
            return p
    for p in subs:
        if other is not None and not other and re.fullmatch(r'[GRS][A-Z0-9]{5}', p.name):
            other.append(p.name)
    for p in subs:
        found = find_game_dir(p, depth + 1, other)
        if found:
            return found
    return None


def count_textures(folder):
    return sum(1 for p in folder.rglob('*') if p.is_file() and p.name.lower().startswith('tex1_')
               and p.suffix.lower() in ('.png', '.dds'))


def unpack(pack, dest):
    dest.mkdir(parents=True)
    if pack.suffix.lower() == '.zip':
        with zipfile.ZipFile(pack) as z:
            z.extractall(dest)
        return
    tar = Path(os.environ.get('SystemRoot', r'C:\Windows')) / 'System32' / 'tar.exe' if WINDOWS else shutil.which('bsdtar')
    if not tar or not Path(tar).is_file():
        raise SystemExit('ERROR This kind of archive needs Windows 10 or later (its tar.exe). Unpack it yourself and '
                         'pick the folder.')
    flags = {'creationflags': subprocess.CREATE_NO_WINDOW} if WINDOWS else {}
    if subprocess.run([str(tar), '-xf', str(pack), '-C', str(dest)], capture_output=True, **flags).returncode != 0:
        raise SystemExit("ERROR Couldn't unpack it. Use a .zip, .7z or .rar file (or unpack it yourself and pick "
                         'the folder).')


def main():
    if len(sys.argv) != 3:
        raise SystemExit('ERROR usage: texpack.py PACK SRR_PS5_FOLDER')
    pack, data = Path(sys.argv[1]), Path(sys.argv[2])
    base = pack.name if pack.is_dir() else pack.stem
    name = ''.join(c if c.isascii() and (c.isalnum() or c == '-') else ' ' if c in ' _.' else '_' for c in base)
    name = name[:40].rstrip() or 'Texture pack'
    mods = data / 'mods'
    mods.mkdir(parents=True, exist_ok=True)
    folder, i = name, 2
    while (mods / folder).exists():
        folder = f'{name} ({i})'
        i += 1
    dst = mods / folder
    tmp = mods / '.unpacking'
    shutil.rmtree(tmp, ignore_errors=True)
    try:
        root = pack
        if not pack.is_dir():
            unpack(pack, tmp)
            root = tmp
        other = []
        game = find_game_dir(root, 0, other)
        if game is None and count_textures(root):
            game = root  # a folder of tex1_ files without GXEE8P
        if game is None:
            raise SystemExit("ERROR No textures found: this doesn't look like a Dolphin texture pack." if not other
                             else f'ERROR This pack is for another game ({other[0]}). Sonic Riders (USA) packs have a '
                                  'GXEE8P folder.')
        dst.mkdir()
        if pack.is_dir():
            shutil.copytree(game, dst / 'textures')
        else:
            shutil.move(str(game), str(dst / 'textures'))
        for txt in root.glob('*.txt'):  # the pack's credits and licence go along with it
            shutil.copy(txt, dst / txt.name)
        n = count_textures(dst / 'textures')
        if not n:
            shutil.rmtree(dst, ignore_errors=True)
            raise SystemExit("ERROR Couldn't copy the pack into the mods folder (disk full?).")
        (dst / 'mod.ini').write_text(f'[mod]\nname={name}\ngame=GXEE8P\n', encoding='utf-8')
        print(f'OK {folder}\t{n}', flush=True)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main()
