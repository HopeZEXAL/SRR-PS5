#!/usr/bin/env python3
"""SRR-PS5: puts the Windows builder together (run on Linux, after `ninja` for --target ps5).

  make_package.py OUT [--zip] --python-win TAR --llvm-win TAR --llvm-mingw DIR --native-tool-exe EXE
                      [--zstandard WHEEL] [--ps5-vulkan DIR] [--sdl-ps5 DIR]

OUT/SRR-PS5-Builder/ gets:
  SRR-PS5-Builder.exe   starts builder/gui.py with python/pythonw.exe (builder/host/launcher.c)
  python/               Python for Windows (python-build-standalone, with tkinter)
  builder/              build.py, gui.py; recomp/ (the recompiler and its configuration, extract_iso.py,
                        ); runtime/ (everything but the game code, compiled: libsrr_runtime.a, SDL,
                        RADV, the payload SDK's headers and libraries, the link recipe); title/PPSA48221 (the title
                        without eboot.bin); tools/ (clang, ld.lld, llvm-readelf, ps5-native-tool)
  README.txt, CREDITS.txt

Nothing game-derived goes in: the runtime objects are compiled from the repository's own source (the
generated build/gen objects are left out), and the title template is the built title minus eboot.bin.
The package is checked for that at the end (no build_gen object, no main.dol / _Main.rel / .iso).
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[2]
TITLE_ID = 'PPSA48221'


def sh(*args, **kw):
    subprocess.run([str(a) for a in args], check=True, **kw)


def radv_recipe(vk, sdk):
    """PS5_Vulkan's tools/radv-link.sh link flags, as JSON (without the paths of this machine)."""
    script = ('source "$1/tools/radv-link.sh"; radv_link_recipe "$1" "$2" "$1/.deps/native/radv-release/lib/'
              'libvulkan_radeon.ps5.a" >/dev/null; printf "%s\\n" "${radv_link_flags[@]}"')
    out = subprocess.run(['bash', '-c', script, '_', vk, sdk], capture_output=True, text=True, check=True).stdout
    flags = out.split('\n')
    flags = [f for f in flags if f]
    # the version script is passed by build.py from link/
    i = flags.index('--version-script')
    del flags[i:i + 2]
    return flags


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('out', type=Path)
    ap.add_argument('--zip', action='store_true')
    ap.add_argument('--python-win', type=Path, required=True)
    ap.add_argument('--llvm-win', type=Path, required=True)
    ap.add_argument('--llvm-mingw', type=Path, required=True)
    ap.add_argument('--pillow', type=Path, required=True, help='Pillow wheel for Python 3.12 on Windows (title pictures)')
    ap.add_argument('--pillow-license', type=Path, required=True, help="Pillow's licence text")
    ap.add_argument('--bc7enc', type=Path, required=True, help="bc7enc.exe (Richard Geldreich's BC7 encoder) for "
                    'the title background and logo, as the Free Riders builder has it')
    ap.add_argument('--bc7enc-license', type=Path, required=True)
    ap.add_argument('--native-tool-exe', type=Path, help='ps5-native-tool for Windows (PS5_Vulkan tooling/native)')
    ap.add_argument('--ps5-vulkan', type=Path, required='PS5_VULKAN' not in os.environ,
                    default=Path(os.environ.get('PS5_VULKAN', '.')))
    ap.add_argument('--sdl-ps5', type=Path, required='SDL_PS5' not in os.environ,
                    default=Path(os.environ.get('SDL_PS5', '.')))
    ap.add_argument('--clang-rt', type=Path,
                    default=Path('/usr/lib/llvm-18/lib/clang/18/lib/linux/libclang_rt.builtins-x86_64.a'))
    a = ap.parse_args()

    vk, sdl = a.ps5_vulkan.resolve(), a.sdl_ps5.resolve()
    sdk = vk / '.deps/native/ps5-payload-sdk'
    native = vk / 'tooling/native'
    build = ROOT / 'build/ps5'
    pkg = a.out.resolve() / 'SRR-PS5-Builder'
    if pkg.exists():
        shutil.rmtree(pkg)
    b = pkg / 'builder'
    r = b / 'runtime'
    for d in ('lib', 'obj', 'stubs', 'link', 'include', 'sdk'):
        (r / d).mkdir(parents=True)

    def cc(*args):
        sh('sh', vk / 'tooling/prospero-clang18', *args, env=dict(os.environ, PS5_PAYLOAD_SDK=str(sdk)))

    # ---- the runtime: every object of the title but the generated game code ----
    q = subprocess.run(['ninja', '-t', 'query', 'build/ps5/title.stamp'], cwd=ROOT, capture_output=True, text=True,
                       check=True).stdout
    inputs = q.split('input:', 1)[1].split('outputs:', 1)[0].split()
    objects = [ROOT / o for o in inputs if o.endswith('.o')]
    runtime = [o for o in objects if not o.name.startswith('build_gen_')]
    assert len(objects) - len(runtime) >= 30 and runtime, 'unexpected title inputs'
    sh('llvm-ar-18' if shutil.which('llvm-ar-18') else 'llvm-ar', 'rcs', r / 'lib/libsrr_runtime.a', *runtime)
    shutil.copy(sdl / 'lib/libSDL2.a', r / 'lib')
    shutil.copy(vk / '.deps/native/radv-release/lib/libvulkan_radeon.ps5.a', r / 'lib')
    # no debug information in the package (the title's eboot.bin keeps none either way that matters on the console;
    # RADV's archive is 260 MB with it, 30-odd without)
    strip = 'llvm-strip-18' if shutil.which('llvm-strip-18') else 'llvm-strip'
    sh(strip, '--strip-debug', r / 'lib/libvulkan_radeon.ps5.a', r / 'lib/libsrr_runtime.a', r / 'lib/libSDL2.a')
    shutil.copy(a.clang_rt, r / 'lib/libclang_rt.builtins-x86_64.a')
    flags = ['-std=c++20', '-O2', '-fno-exceptions', '-fno-rtti', '-ffunction-sections', '-fdata-sections']
    cc(*flags, '-c', native / 'app_crt.cpp', '-o', r / 'obj/app_crt.o')
    cc(*flags, '-c', native / 'app_cpp_runtime.cpp', '-o', r / 'obj/app_cpp_runtime.o')
    for library, source in (('libSceAgc', 'agc_canary_link_stub.c'), ('libSceAgcDriver', 'agc_driver_canary_link_stub.c')):
        obj = r / 'obj' / (library + '_stub.o')
        cc('-std=c11', '-O2', '-fPIC', '-c', vk / 'vendor/ps5/sdk/stubs' / source, '-o', obj)
        sh('bash', sdk / 'bin/prospero-lld', '--shared', '-soname', library + '.prx', '-o', r / 'stubs' / (library + '.so'), obj)
        obj.unlink()
    shutil.copy(vk / 'tooling/psbc/ps5-pie-unwind.ld', r / 'link')
    shutil.copy(native / 'app-symbols.map', r / 'link')
    shutil.copy(native / 'ps5-pie.ld', r / 'link')  # INCLUDEd by ps5-pie-unwind.ld
    shutil.copy(vk / 'build/radv-platform-local.map', r / 'link')
    (r / 'link/link.json').write_text(json.dumps({'flags': radv_recipe(vk, sdk)}, indent=1) + '\n')
    shutil.copytree(sdk / 'target/include', r / 'sdk/include')
    shutil.copytree(sdk / 'target/lib', r / 'sdk/lib', ignore=shutil.ignore_patterns('ps5-native-tool'))
    for h in ('runtime/include/ppc.h', 'runtime/include/recomp_table.h', 'runtime/src/platform/ps5/ps5_compat.h'):
        shutil.copy(ROOT / h, r / 'include')

    # ---- the recompiler, its configuration and the disc tools ----
    rc = b / 'recomp'
    shutil.copytree(ROOT / 'tools/recomp', rc / 'recomp', ignore=shutil.ignore_patterns('__pycache__'))
    for f in ('tools/gcbin.py', 'tools/extract_iso.py', 'ps5/weak_zero.py'):
        shutil.copy(ROOT / f, rc)
    shutil.copytree(ROOT / 'config/GXEE8P', rc / 'config/GXEE8P')

    # ---- the title without its eboot.bin ----
    shutil.copytree(build / 'dist' / TITLE_ID, b / 'title' / TITLE_ID, ignore=shutil.ignore_patterns('eboot.bin'))
    # the window can't show the background's DDS: a PNG copy of it beside the title (art.default_picture)
    from PIL import Image
    with Image.open(b / 'title' / TITLE_ID / 'sce_sys/pic0.dds') as pic0:
        pic0.convert('RGB').resize((1920, 1080), Image.LANCZOS).save(b / 'title/background.png', optimize=True)

    # ---- the builder itself ----
    for f in ('build.py', 'gui.py', 'texpack.py', 'art.py'):
        shutil.copy(ROOT / 'ps5/builder/app' / f, b)
    shutil.copy(ROOT / 'ps5/art/icon.png', b / 'icon.png') if (ROOT / 'ps5/art/icon.png').is_file() else None

    # ---- Windows programs ----
    t = b / 'tools'
    (t / 'llvm/bin').mkdir(parents=True)
    with tarfile.open(a.llvm_win) as tf:
        top = tf.getmembers()[0].name.split('/')[0]
        wanted = {f'{top}/bin/{n}': n for n in ('clang.exe', 'ld.lld.exe', 'llvm-readelf.exe', 'lld.exe',
                                                  'llvm-readobj.exe')}
        for m in tf:
            if m.name in wanted and m.isfile():
                with tf.extractfile(m) as src, open(t / 'llvm/bin' / wanted[m.name], 'wb') as dst:
                    shutil.copyfileobj(src, dst)
            elif m.name.startswith(f'{top}/lib/clang/18/include/') and m.isfile():
                dest = t / 'llvm' / m.name[len(top) + 1:]
                dest.parent.mkdir(parents=True, exist_ok=True)
                with tf.extractfile(m) as src, open(dest, 'wb') as dst:
                    shutil.copyfileobj(src, dst)
            elif m.name in wanted and (m.issym() or m.islnk()):
                target = m.linkname.split('/')[-1]
                shutil.copy(t / 'llvm/bin' / target, t / 'llvm/bin' / wanted[m.name])
        for need in ('clang.exe', 'ld.lld.exe', 'llvm-readelf.exe'):
            if not (t / 'llvm/bin' / need).is_file():
                # ld.lld.exe / llvm-readelf.exe are copies of lld.exe / llvm-readobj.exe in some releases
                alias = {'ld.lld.exe': 'lld.exe', 'llvm-readelf.exe': 'llvm-readobj.exe'}.get(need)
                if alias and (t / 'llvm/bin' / alias).is_file():
                    shutil.copy(t / 'llvm/bin' / alias, t / 'llvm/bin' / need)
                else:
                    sys.exit(f'{need} not found in {a.llvm_win}')
    for extra in ('lld.exe', 'llvm-readobj.exe'):
        (t / 'llvm/bin' / extra).unlink(missing_ok=True)
    with tarfile.open(a.llvm_win) as tf:
        for m in tf:
            if m.name.endswith('/include/llvm/Support/LICENSE.TXT'):
                with tf.extractfile(m) as src, open(t / 'llvm/LICENSE.TXT', 'wb') as dst:
                    shutil.copyfileobj(src, dst)
                break
    shutil.copy(a.bc7enc, t / 'bc7enc.exe')
    if a.native_tool_exe:
        shutil.copy(a.native_tool_exe, t / 'ps5-native-tool.exe')
    else:
        print('warning: no --native-tool-exe; the package cannot sign the title until it is added', file=sys.stderr)
    with tarfile.open(a.python_win) as tf:
        tf.extractall(pkg, filter='data')  # python/
    import zipfile
    with zipfile.ZipFile(a.pillow) as z:  # the title-picture crop window and the build's resizing (art.py)
        z.extractall(pkg / 'python/Lib/site-packages')
    mingw = a.llvm_mingw / 'bin'
    from PIL import Image  # the window's icon, from HopeZEXAL's icon (ps5/art/icon.png, not in git)
    icon = ROOT / 'ps5/art/icon.png'
    if not icon.is_file():
        sys.exit('ps5/art/icon.png is needed for the builder icon')
    Image.open(icon).convert('RGBA').save(ROOT / 'ps5/builder/host/app.ico',
                                          sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
    sh(mingw / 'x86_64-w64-mingw32-windres', ROOT / 'ps5/builder/host/launcher.rc', '-O', 'coff',
       '-o', pkg / 'launcher.res', cwd=ROOT / 'ps5/builder/host')
    sh(mingw / 'x86_64-w64-mingw32-clang', '-O2', '-municode', '-mwindows', '-static',
       ROOT / 'ps5/builder/host/launcher.c', pkg / 'launcher.res', '-o', pkg / 'SRR-PS5-Builder.exe')
    (pkg / 'launcher.res').unlink()
    for f in ('README.txt', 'CREDITS.txt'):
        shutil.copy(ROOT / 'ps5/builder/windows' / f, pkg)
    shutil.copytree(b / 'title' / TITLE_ID / 'licenses', pkg / 'licenses')
    shutil.copy(t / 'llvm/LICENSE.TXT', pkg / 'licenses/LLVM.txt')
    shutil.copy(a.pillow_license, pkg / 'licenses/Pillow.txt')
    shutil.copy(a.bc7enc_license, pkg / 'licenses/bc7enc.txt')
    shutil.copy(pkg / 'python/LICENSE.txt', pkg / 'licenses/Python.txt') if (pkg / 'python/LICENSE.txt').is_file() else None

    # ---- nothing from the game ----
    bad = [p for p in pkg.rglob('*') if p.is_file() and (
        p.name.startswith('build_gen_') or p.name.lower() in ('main.dol', '_main.rel', 'sonicr.str', 'eboot.bin')
        or p.suffix.lower() in ('.iso', '.rvz', '.gci', '.raw'))]
    if bad:
        sys.exit('game-derived files in the package: ' + ', '.join(map(str, bad[:10])))
    with open(r / 'lib/libsrr_runtime.a', 'rb') as f:
        members = subprocess.run(['llvm-ar-18' if shutil.which('llvm-ar-18') else 'llvm-ar', 't', f.name],
                                 capture_output=True, text=True, check=True).stdout.split()
    if any(m.startswith('build_gen_') for m in members):
        sys.exit('generated game code in libsrr_runtime.a')
    print(f'package: {pkg}')
    if a.zip:
        z = shutil.make_archive(str(a.out.resolve() / 'SRR-PS5-Builder'), 'zip', a.out.resolve(), 'SRR-PS5-Builder')
        print(f'zip: {z} ({os.path.getsize(z) >> 20} MB)')


if __name__ == '__main__':
    main()
