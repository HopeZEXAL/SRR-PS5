#!/usr/bin/env python3
"""SRR-PS5 (Sonic Riders for PS5): the builder.

Makes the PS5 title (PPSA48221/) and the console's data folder (srr-ps5/) from
your own Sonic Riders disc image. Nothing from the game is in this builder:
the game code is recompiled here from your disc's main.dol and _Main.rel, and
the disc image itself is what the game reads on the console.

  build.py DISC OUTPUT [--jobs N] [--keep-work] [--skip-data] [--fresh]
           [--icon IMAGE [--icon-crop X,Y,W,H]] [--background IMAGE [--background-crop X,Y,W,H]]
           [--logo IMAGE [--logo-crop X,Y,W,H] [--logo-place X,Y,W]]

DISC is the disc image: a 1:1 .iso of Sonic Riders (USA, GXEE8P revision 0)
(an .rvz is converted to .iso in Dolphin first). OUTPUT gets:
  OUTPUT/PPSA48221/   install it as a homebrew title
  OUTPUT/srr-ps5/     copy it to /data/srr-ps5 on the console
Progress goes to stdout as "STEP n/5 text" and "PERCENT p" lines (gui.py reads them).

A build that stops keeps its work folder (OUTPUT/srr-build-work), and the next build from the same disc with
the same builder carries on from there: finished steps are skipped and compiled files kept. --fresh starts
over. --icon / --background / --logo: the player's own pictures for the title (art.py), cut to the crop given:
the background as sce_sys/pic0.dds and pic1.dds, the logo over it on the start screen as pic2.dds (3840x2160
BC7 DDS files made with bc7enc, as the Free Riders port's builder makes them).

The steps are the ones of the Linux build (configure.py --target ps5 and
ps5/link_title.sh), with the runtime already compiled: runtime/lib holds
everything but the game code, built from the source in the repository.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

HERE = Path(__file__).resolve().parent
WINDOWS = os.name == 'nt'
EXE = '.exe' if WINDOWS else ''
STEPS = 5
TITLE_ID = 'PPSA48221'
ISO_SHA1 = 'ce0cecf57034bef8bab7d6f588ce92c85a849613'  # Redump: Sonic Riders (USA) (En,Ja,Fr,De,Es,It)
ISO_SIZE = 1459978240
# No console window for each program when the builder runs from the window.
NO_WINDOW = {'creationflags': subprocess.CREATE_NO_WINDOW} if WINDOWS else {}


def step(n, text):
    print(f'STEP {n}/{STEPS} {text}', flush=True)


def percent(p):
    print(f'PERCENT {p:.1f}', flush=True)


def tool(name):
    """A program of the builder (tools/), or on PATH while developing."""
    for folder in (HERE / 'tools', HERE / 'tools' / 'llvm' / 'bin'):
        path = folder / (name + EXE)
        if path.is_file():
            return str(path)
    found = shutil.which(name) or (shutil.which(name + '-18') if not WINDOWS else None)
    if not found:
        raise SystemExit(f'missing tool: {name}')
    return found


def run(args, log, **kw):
    with open(log, 'a', encoding='utf-8', errors='replace') as out:
        out.write('$ ' + ' '.join(str(a) for a in args)[:4000] + '\n')
        out.flush()
        try:
            result = subprocess.run([str(a) for a in args], stdout=out, stderr=subprocess.STDOUT, **NO_WINDOW, **kw)
        except OSError as error:
            raise SystemExit(f'{Path(str(args[0])).name} could not start: {error}')
    if result.returncode != 0:
        raise SystemExit(f'{Path(str(args[0])).name} failed (exit {result.returncode}); see {log}')


def python_script(script, *args):
    """A Python script of the builder, with this Python, isolated (-I: no user site, no script-folder imports
    of another Python)."""
    return [sys.executable, '-I', HERE / 'recomp' / script, *args]


# ---- 1. the disc image ----
def sha1_with_progress(path, start, end):
    h = hashlib.sha1()
    size = path.stat().st_size
    done = 0
    with open(path, 'rb') as f:
        while chunk := f.read(8 << 20):
            h.update(chunk)
            done += len(chunk)
            percent(start + (end - start) * done / max(1, size))
    return h.hexdigest()


def check_disc(disc, baserom, log, copy=True):
    """The disc as a 1:1 ISO in srr-ps5/baserom (the game reads it there on the console): checked and copied.
    Compressed images (RVZ and the like) are refused; Dolphin converts them to ISO."""
    with open(disc, 'rb') as f:
        head = f.read(8)
    if head[:4] in (b'RVZ\x01', b'WIA\x01') or head[:4] in (b'CISO', b'\x01\xC0\x0B\xB1'):
        raise SystemExit('This is a compressed image (RVZ, WIA, CISO or GCZ); the builder needs a plain .iso. '
                         'Convert it in Dolphin: right-click the game, "Convert File...", format ISO.')
    if head[:6] != b'GXEE8P':
        raise SystemExit(f'This is not Sonic Riders (USA): the disc ID is {head[:6]!r}, GXEE8P is needed.')
    if head[7] != 0:
        raise SystemExit(f'This is revision {head[7]} of the disc; revision 0 is supported.')
    if disc.stat().st_size != ISO_SIZE or sha1_with_progress(disc, 0, 50) != ISO_SHA1:
        raise SystemExit('The image does not match the known-good dump. A clean 1:1 dump (Redump: "Sonic Riders '
                         '(USA) (En,Ja,Fr,De,Es,It)") is needed; trimmed, modified or CISO/GCZ images do not work.')
    if not copy:
        return disc  # --skip-data: read where it is
    baserom.mkdir(parents=True, exist_ok=True)
    target = baserom / disc.name
    for old in baserom.glob('*.iso'):
        if old.name != target.name:
            old.unlink()  # one image only: the game takes the first .iso it finds
    if not (target.is_file() and target.stat().st_size == ISO_SIZE and target.stat().st_mtime >= disc.stat().st_mtime):
        partial = target.with_suffix('.iso.part')
        size, done = disc.stat().st_size, 0
        with open(disc, 'rb') as src, open(partial, 'wb') as dst:
            while chunk := src.read(8 << 20):
                dst.write(chunk)
                done += len(chunk)
                percent(50 + 50 * done / size)
        os.replace(partial, target)
    return target


# ---- 3. the game code: main.dol and _Main.rel recompiled to C (tools/recomp/gcrecomp.py) ----
def recompile(iso, work, log, extracted=None):
    baserom = work / 'baserom'
    if extracted:
        shutil.copytree(extracted, baserom)
    else:
        run(python_script('extract_iso.py', iso, baserom, '--no-verify-iso'), log)  # checks each file's SHA-1
    run(python_script('recomp/gcrecomp.py', HERE / 'recomp' / 'config' / 'GXEE8P', baserom, work / 'gen'), log)
    for f in baserom.iterdir():
        f.unlink()
    baserom.rmdir()
    return sorted((work / 'gen').glob('code_*.c')) + [work / 'gen' / 'table.c']


# ---- 4. compiling for the PS5 (configure.py's flags for build/gen) ----
def clang_args(gen):
    r = HERE / 'runtime'
    return ['-target', 'x86_64-sie-ps5', '-fvisibility-nodllstorageclass=default',
            '-isysroot', r / 'sdk', '-isystem', r / 'sdk/include',
            '-fno-stack-protector', '-fno-plt', '-femulated-tls', '-fdenormal-fp-math=ieee',
            '-std=gnu11', '-I', r / 'include', '-I', gen, '-DSR_PS5', '-D_BSD_SOURCE',
            '-include', r / 'include/ps5_compat.h', '-pthread', '-ffunction-sections', '-fdata-sections',
            '-O2', '-ffp-contract=off', '-fno-strict-aliasing', '-fwrapv', '-w']


def compile_code(sources, gen, objects, jobs, log):
    objects.mkdir(parents=True, exist_ok=True)
    clang = tool('clang')
    base = [str(a) for a in clang_args(gen)]
    # the biggest files first, so the last ones to finish are small
    sources = sorted(sources, key=lambda s: -s.stat().st_size)

    def one(source):
        out = objects / (source.stem + '.o')
        # written under another name and renamed when complete, so a file left by a stopped build is never taken
        # for a finished one
        partial = objects / (source.stem + '.o.part')
        result = subprocess.run([clang, *base, '-c', str(source), '-o', str(partial)],
                                capture_output=True, text=True, **NO_WINDOW)
        if result.returncode == 0:
            os.replace(partial, out)
        return source, out, result

    outputs = []
    # kept from a build that stopped part-way through this step
    for source in [s for s in sources if (objects / (s.stem + '.o')).is_file()]:
        outputs.append(objects / (source.stem + '.o'))
        sources.remove(source)
    done = len(outputs)
    total = done + len(sources)
    if done:
        percent(done * 100 / total)
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        for future in as_completed([pool.submit(one, s) for s in sources]):
            source, out, result = future.result()
            if result.returncode != 0:
                with open(log, 'a', encoding='utf-8', errors='replace') as f:
                    f.write(f'{source}\n{result.stdout}{result.stderr}\n')
                raise SystemExit(f'compiling {source.name} failed; see {log}')
            outputs.append(out)
            done += 1
            percent(done * 100 / total)
    return sorted(outputs)


# ---- 5. linking and signing (as ps5/link_title.sh) ----
def link_title(objects, work, title, log):
    r = HERE / 'runtime'
    lib = r / 'sdk/lib'
    link_json = json.loads((r / 'link/link.json').read_text(encoding='utf-8'))
    lld = tool('ld.lld')
    stubs = sorted((r / 'stubs').glob('*.so'))
    sdk_so = sorted(lib.glob('*.so'))
    elf = work / 'llvm-pie.elf'
    # the game's relative file paths go under /data/srr-ps5 (runtime/src/platform/ps5/ps5_paths.c)
    wraps = ['--wrap=' + f for f in ('fopen', 'freopen', 'open', 'opendir', 'mkdir', 'stat', 'remove', 'unlink',
                                     'rmdir', 'rename')]

    def link(extra):
        # the arguments go in a response file: with the weak symbols they are far longer than a Windows command
        # line may be (32767 characters). lld reads it GNU-style, so paths use forward slashes, quoted.
        arguments = ['-m', 'elf_x86_64', '-pie', '--eh-frame-hdr', '-z', 'max-page-size=0x4000',
                     '-mllvm', '-emulated-tls',
                     '-T', r / 'link/ps5-pie-unwind.ld', '-L', r / 'link', '--eh-frame-hdr', *link_json['flags'],
                     '--version-script', r / 'link/radv-platform-local.map',
                     '--version-script', r / 'link/app-symbols.map', '--exclude-libs=ALL', '--gc-sections',
                     '-e', '_start', '-o', elf, *wraps, *extra,
                     r / 'obj/app_crt.o', r / 'obj/app_cpp_runtime.o',
                     '--whole-archive', r / 'lib/libsrr_runtime.a', '--no-whole-archive', *objects,
                     r / 'lib/libSDL2.a', *stubs, lib / 'libc++experimental.a',
                     '-L', lib, '--whole-archive', r / 'lib/libvulkan_radeon.ps5.a', '--no-whole-archive',
                     '--start-group', lib / 'libc++.a', lib / 'libc++abi.a', lib / 'libunwind.a',
                     r / 'lib/libclang_rt.builtins-x86_64.a', lib / 'libps5platform.a', '--end-group',
                     '--as-needed', *sdk_so, '--hash-style=gnu']
        response = work / 'link.rsp'
        response.write_text('\n'.join('"' + str(a).replace('\\', '/').replace('"', '\\"') + '"' for a in arguments)
                            + '\n', encoding='utf-8')
        run([lld, f'@{response}'], log)

    link([])
    percent(40)
    # weak symbols the console's libraries do not export resolve to zero (ps5/weak_zero.py)
    weak = subprocess.run([sys.executable, '-I', HERE / 'recomp/weak_zero.py', tool('llvm-readelf'), elf, *stubs,
                           *sdk_so], capture_output=True, text=True, check=True, **NO_WINDOW).stdout.split()
    if weak:
        link(weak)
    percent(70)
    native = tool('ps5-native-tool')
    eboot_elf = work / 'eboot.elf'
    run([native, 'link', '--in', elf, '--out', eboot_elf, '--stub-dir', lib,
         *sum((['--stub', s] for s in stubs), []),
         '--module-sdk', '0x02000009', '--companion-sdk', '0x08050001', '--file-name', 'eboot.elf'], log)
    if title.exists():
        shutil.rmtree(title)
    shutil.copytree(HERE / 'title' / TITLE_ID, title)
    run([native, 'self', '--sign', '--in', eboot_elf, '--out', title / 'eboot.bin', '--magic', '0x1D3D154F'], log)
    run([native, 'self', '--inspect', '--file', title / 'eboot.bin'], log)
    percent(100)


def title_pictures(args, title, log):
    """The player's own icon and background, if they chose any (art.py)."""
    import art
    for kind in art.KINDS:
        source = getattr(args, kind['name'])
        if not source:
            continue
        crop = getattr(args, kind['name'] + '_crop')
        try:
            from PIL import Image, ImageOps
            with Image.open(source) as image:
                width, height = ImageOps.exif_transpose(image).size
            if kind.get('free'):
                box = [int(v) for v in crop.split(',')] if crop else [0, 0, width, height]
                place = [int(v) for v in args.logo_place.split(',')] if args.logo_place else None
                art.render_logo(source, box, place, title / 'sce_sys' / kind['file'], tool('bc7enc'),
                                title / 'sce_sys' / kind['png'])
                with open(log, 'a', encoding='utf-8') as out:
                    out.write(f'{kind["title"]}: {source} {box} at {place or "the default place"}\n')
                continue
            box = [int(v) for v in crop.split(',')] if crop else art.fit_box(width, height, kind['size'][0] / kind['size'][1])
            out = title / 'sce_sys' / kind['file']
            art.render(source, box, kind['size'], out, tool('bc7enc') if out.suffix == '.dds' else None)
            for copy in kind.get('also', ()):
                shutil.copyfile(out, title / 'sce_sys' / copy)
            with open(log, 'a', encoding='utf-8') as out:
                out.write(f'{kind["title"]}: {source} {box}\n')
        except Exception as error:
            raise SystemExit(f'the {kind["title"].lower()} could not be made from {source}: {error}')


# ---- carrying on after a build that stopped ----
def builder_fingerprint():
    """What the builder is made of: a new or changed builder starts over."""
    digest = hashlib.sha256()
    for path in sorted(HERE.rglob('*')):
        if path.is_file() and '__pycache__' not in path.parts:
            info = path.stat()
            digest.update(f'{path.relative_to(HERE).as_posix()}\0{info.st_size}\0{int(info.st_mtime)}\n'.encode())
    return digest.hexdigest()


def disc_identity(disc):
    info = disc.stat()
    return {'path': str(disc), 'size': info.st_size, 'modified': int(info.st_mtime)}


class Progress:
    """The steps finished so far, in OUTPUT/srr-build-work/progress.json."""

    def __init__(self, work, expect, fresh):
        self.file = work / 'progress.json'
        self.expect = expect
        self.done = []
        try:
            saved = json.loads(self.file.read_text())
            if not fresh and all(saved.get(k) == v for k, v in self.expect.items()):
                self.done = list(saved.get('done', []))
        except (OSError, ValueError):
            pass
        self.resuming = bool(self.done)

    def __contains__(self, name):
        return name in self.done

    def finish(self, name):
        if name not in self.done:
            self.done.append(name)
        self.file.write_text(json.dumps({**self.expect, 'done': self.done}, indent=1))

    def forget(self, *names):
        self.done = [d for d in self.done if d not in names]
        self.file.write_text(json.dumps({**self.expect, 'done': self.done}, indent=1))


def default_jobs():
    """One compiler per processor, as far as memory allows (the biggest generated files peak at about
    a gigabyte each)."""
    cpus = os.cpu_count() or 2
    try:
        if WINDOWS:
            import ctypes

            class Status(ctypes.Structure):
                _fields_ = [('length', ctypes.c_ulong), ('load', ctypes.c_ulong), ('total', ctypes.c_ulonglong),
                            ('available', ctypes.c_ulonglong), ('page_total', ctypes.c_ulonglong),
                            ('page_available', ctypes.c_ulonglong), ('virtual_total', ctypes.c_ulonglong),
                            ('virtual_available', ctypes.c_ulonglong), ('extended', ctypes.c_ulonglong)]
            status = Status()
            status.length = ctypes.sizeof(Status)
            ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
            available = status.available
        else:
            available = os.sysconf('SC_AVPHYS_PAGES') * os.sysconf('SC_PAGE_SIZE')
        return max(1, min(cpus, int(available // (1 << 30))))
    except Exception:
        return max(1, cpus // 2)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('disc', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--jobs', type=int, default=0, help='compilers at once (default: by processors and memory)')
    parser.add_argument('--keep-work', action='store_true')
    parser.add_argument('--skip-data', action='store_true',
                        help='make the title only (the disc image is checked and read, not copied)')
    parser.add_argument('--fresh', action='store_true', help='start over, even after a build that stopped')
    for name in ('icon', 'background', 'logo'):
        parser.add_argument(f'--{name}', type=Path, help=f'your own image for the title {name}')
        parser.add_argument(f'--{name}-crop', help='the part of it to use: x,y,width,height in its pixels')
    parser.add_argument('--logo-place', help='where the logo goes: x,y,width on the 3840x2160 start screen')
    parser.add_argument('--baserom', type=Path, help=argparse.SUPPRESS)  # testing: main.dol and _Main.rel already out
    args = parser.parse_args()
    args.jobs = args.jobs or default_jobs()
    disc, output = args.disc.resolve(), args.output.resolve()
    if not disc.is_file() and not args.baserom:
        raise SystemExit(f'disc image not found: {disc}')
    output.mkdir(parents=True, exist_ok=True)
    work = output / 'srr-build-work'
    work.mkdir(exist_ok=True)
    expect = {'builder': builder_fingerprint(), 'skip_data': args.skip_data,
              'disc': disc_identity(disc) if not args.baserom else str(args.baserom)}
    progress = Progress(work, expect, args.fresh)
    if not progress.resuming:
        shutil.rmtree(work)
        work.mkdir()
    log = output / 'srr-build.log'
    header = (f'SRR-PS5 builder, {time.ctime()}, {args.jobs} compilers at once'
              + (f', carrying on (done: {", ".join(progress.done)})' if progress.resuming else '') + '\n')
    if progress.resuming:
        with open(log, 'a', encoding='utf-8') as out:
            out.write('\n' + header)
        print(f'RESUME {" ".join(progress.done)}', flush=True)
    else:
        log.write_text(header, encoding='utf-8')
    started = time.time()

    data = output / 'srr-ps5'
    gen = work / 'gen'
    step(1, 'Checking the disc image' if args.skip_data else 'Checking and copying the disc image')
    need_disc = not ('recomp' in progress and gen.is_dir())
    if args.baserom:
        iso = None
    elif args.skip_data:
        iso = check_disc(disc, None, log, copy=False) if need_disc else None
    elif 'disc' in progress and any((data / 'baserom').glob('*.iso')):
        iso = next((data / 'baserom').glob('*.iso'))
        percent(100)
    else:
        progress.forget('disc')
        iso = check_disc(disc, data / 'baserom', log)
        progress.finish('disc')
    if not args.skip_data:
        for sub in ('saves', 'mods'):
            (data / sub).mkdir(parents=True, exist_ok=True)

    step(2, 'Recompiling the game code')
    if not need_disc:
        sources = sorted(gen.glob('code_*.c')) + [gen / 'table.c']
        percent(100)
    else:
        # new code to compile: what was compiled from the old is no use
        progress.forget('recomp')
        shutil.rmtree(gen, ignore_errors=True)
        shutil.rmtree(work / 'obj', ignore_errors=True)
        shutil.rmtree(work / 'baserom', ignore_errors=True)
        sources = recompile(iso, work, log, args.baserom)
        progress.finish('recomp')
    step(3, 'Compiling for the PS5 (the longest step)')
    objects = compile_code(sources, gen, work / 'obj', args.jobs, log)

    step(4, 'Linking and signing the title')
    title = output / TITLE_ID
    link_title(objects, work, title, log)
    title_pictures(args, title, log)

    step(5, 'Finishing')
    if not args.keep_work:
        shutil.rmtree(work, ignore_errors=True)
    minutes = (time.time() - started) / 60
    with open(log, 'a', encoding='utf-8') as out:
        out.write(f'DONE {time.ctime()}, {minutes:.1f} minutes\n')
    print(f'DONE {minutes:.1f} minutes', flush=True)
    print(f'Copy {title} to /data/homebrew/ and {data} to /data/srr-ps5 on the console.', flush=True)


if __name__ == '__main__':
    try:
        main()
    except SystemExit as stop:
        if stop.code not in (None, 0) and not isinstance(stop.code, int):
            print(f'ERROR {stop.code}', flush=True)
            try:
                with open(Path(sys.argv[2]).resolve() / 'srr-build.log', 'a', encoding='utf-8') as out:
                    out.write(f'ERROR {stop.code}\n')
            except (OSError, IndexError):
                pass
        raise
