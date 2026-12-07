#!/usr/bin/env bash
# SRR-PS5: links the runtime and the generated game code into a homebrew title folder,
# <out>/dist/<title id> (eboot.bin, sce_sys/, sce_module/), the way FRR-PS5's ps5/title/link_game.sh and
# PS5_Vulkan's tools/radv-link.sh do it.
#   link_title.sh OUT_DIR OBJECTS.rsp      (configure.py --target ps5 runs it from build.ninja)
# Environment: PS5_VULKAN (PS5_Vulkan checkout, RADV release built), SDL_PS5 (SDL 2 built for the PS5).
# The title contains generated game code: never publish it (CLAUDE.md, hard rule 1).
set -euo pipefail
out=$1 rsp=$2
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
root=$(cd -- "$here/.." && pwd)
vk=${PS5_VULKAN:?PS5_VULKAN: the PS5_Vulkan checkout}
sdl=${SDL_PS5:?SDL_PS5: SDL 2 built for the PS5}
sdk_root="$vk/.deps/native/ps5-payload-sdk"
archive="$vk/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a"
native="$vk/tooling/native"
tool="$vk/build/host/ps5-native-tool"  # PS5_Vulkan's host tool, built the way its tools/build.sh does
param=${SRR_PARAM:-$here/param.json}  # SRR_PARAM: another title (ps5/probe/param.json)
title_id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' "$param")
work="$out/title"
mkdir -p "$work/obj" "$work/stubs"
cc() { PS5_PAYLOAD_SDK="$sdk_root" sh "$vk/tooling/prospero-clang18" "$@"; }

mapfile -t objects < <(tr ' ' '\n' < "$rsp" | sed '/^$/d')
# the game: relative file paths go under /data/srr-ps5 (runtime/src/platform/ps5/ps5_paths.c)
wraps=()
if printf '%s\n' "${objects[@]}" | grep -q 'ps5_paths'; then
    for f in fopen freopen open opendir mkdir stat remove unlink rmdir rename; do wraps+=(--wrap="$f"); done
fi
cc -std=c++20 -O2 -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -c "$native/app_crt.cpp" -o "$work/obj/app_crt.o"
cc -std=c++20 -O2 -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -c "$native/app_cpp_runtime.cpp" -o "$work/obj/app_cpp_runtime.o"
stubs=() stub_args=()
for library in libSceAgc libSceAgcDriver; do
    source=vendor/ps5/sdk/stubs/agc_canary_link_stub.c
    [[ $library == libSceAgcDriver ]] && source=vendor/ps5/sdk/stubs/agc_driver_canary_link_stub.c
    cc -std=c11 -O2 -fPIC -c "$vk/$source" -o "$work/obj/${library}_stub.o"
    "$sdk_root/bin/prospero-lld" --shared -soname "$library.prx" -o "$work/stubs/$library.so" "$work/obj/${library}_stub.o"
    stubs+=("$work/stubs/$library.so"); stub_args+=(--stub "$work/stubs/$library.so")
done
source "$vk/tools/radv-link.sh"
radv_link_recipe "$vk" "$sdk_root" "$archive" || exit 2
link() {
    "$sdk_root/bin/prospero-lld" "${radv_linker_script[@]}" --eh-frame-hdr "${radv_link_flags[@]}" \
        --version-script "$native/app-symbols.map" --exclude-libs=ALL --gc-sections \
        -e _start -o "$work/llvm-pie.elf" "${wraps[@]}" "$@" \
        "$work/obj/app_crt.o" "$work/obj/app_cpp_runtime.o" "${objects[@]}" "$sdl/lib/libSDL2.a" "${stubs[@]}" \
        "$sdk_root/target/lib/libc++experimental.a" \
        "${radv_link_inputs[@]}" --as-needed "$sdk_root"/target/lib/*.so
}
link
# weak symbols the console's libraries do not export resolve to zero (FRR-PS5's weak_zero step)
if [[ -f $here/weak_zero.py ]]; then
    mapfile -t weak_zero < <(python3 "$here/weak_zero.py" "$(command -v llvm-readelf-18 || command -v llvm-readelf)" \
        "$work/llvm-pie.elf" "${stubs[@]}" "$sdk_root"/target/lib/*.so)
    (( ${#weak_zero[@]} )) && link "${weak_zero[@]}"
fi
"$tool" link --in "$work/llvm-pie.elf" --out "$work/eboot.elf" --stub-dir "$sdk_root/target/lib" "${stub_args[@]}" \
    --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
app="$out/dist/$title_id"
rm -rf -- "$app"; mkdir -p "$app/sce_sys" "$app/sce_module"
"$tool" self --sign --in "$work/eboot.elf" --out "$app/eboot.bin" --magic 0x1D3D154F
cp "$param" "$app/sce_sys/param.json"
# icon and background (sce_sys/icon0.png, pic0.dds and pic1.dds, bc7.py): original art drawn by make_art.py (no picture files in git); SRR_ART_TITLE names it
# HopeZEXAL's own icon (ps5/art/icon.png, out of git; SRR_ICON names another), else the drawn art; the
# probe (SRR_ART_TITLE) keeps the drawn art
icon=${SRR_ICON:-$here/art/icon.png}
if [[ -z ${SRR_ART_TITLE:-} && -f $icon ]] && python3 "$here/art_from_icon.py" "$icon" "$app/sce_sys"; then
  echo "art: $icon"
else
  python3 "$here/make_art.py" "$app/sce_sys" "${SRR_ART_TITLE:-SRR-PS5}"
  # its pic0.png as the PS5's 4K BC7 pictures, pic0.dds and pic1.dds (a PNG there is not shown)
  python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); import bc7; from PIL import Image; \
im = Image.open(sys.argv[2]).convert("RGB").resize((3840, 2160), Image.LANCZOS); \
[bc7.save(im, sys.argv[3] + n) for n in ("/pic0.dds", "/pic1.dds")]' "$here" "$app/sce_sys/pic0.png" "$app/sce_sys"
  rm -f "$app/sce_sys/pic0.png"
fi
# the clean-room libc module, rebuilt the way PS5_Vulkan's own titles get it, and checked against its pin
[[ -f $vk/runtime/libc.prx ]] || bash "$vk/tools/rebuild-libc.sh"
(cd "$vk/runtime" && sha256sum --check --strict --quiet libc.prx.sha256)
cp "$vk/runtime/libc.prx" "$app/sce_module/libc.prx"
# licences of what is inside the title
L="$app/licenses"; mkdir -p "$L/Mesa"
cp "$root/LICENSE" "$L/sonic-riders-recomp-MPL-2.0.txt"
cp "$vk/LICENSE" "$L/PS5_Vulkan.txt"
mesa=${PS5_MESA:-$vk/../PS5_Mesa}  # the Mesa fork RADV was built from (PS5_Vulkan tools/build-radv.sh)
[[ -f $mesa/docs/license.rst ]] && cp "$mesa/docs/license.rst" "$L/Mesa/license.rst" || echo "warning: Mesa licence not found ($mesa)" >&2
[[ -d $mesa/licenses ]] && cp -r "$mesa/licenses/." "$L/Mesa/" || true
[[ -f $sdl/LICENSE.txt ]] && cp "$sdl/LICENSE.txt" "$L/SDL2.txt" || true
[[ -f $root/build/ext/volk/LICENSE.md ]] && cp "$root/build/ext/volk/LICENSE.md" "$L/volk.txt" || true
[[ -f $root/build/ext/imgui-1.92.9b/LICENSE.txt ]] && cp "$root/build/ext/imgui-1.92.9b/LICENSE.txt" "$L/imgui.txt" || true
cp "$(dirname -- "$param")/README.txt" "$app/" 2>/dev/null || true
# menu fonts (DejaVu Sans, free licence); SRR_FONTS points at another folder holding them
fonts=${SRR_FONTS:-/usr/share/fonts/truetype/dejavu}
if [[ -f $fonts/DejaVuSans.ttf && -f $fonts/DejaVuSans-Bold.ttf ]]; then
  mkdir -p "$app/fonts" "$L/DejaVu"
  cp "$fonts/DejaVuSans.ttf" "$fonts/DejaVuSans-Bold.ttf" "$app/fonts/"
  for f in /usr/share/doc/fonts-dejavu-core/copyright "$fonts/LICENSE"; do [[ -f $f ]] && cp "$f" "$L/DejaVu/" || true; done
else
  echo "warning: DejaVu fonts not found in $fonts; the menu falls back to the small built-in font" >&2
fi
"$tool" self --inspect --file "$app/eboot.bin" > /dev/null
touch "$out/title.stamp"
printf 'title: %s (eboot.bin %s bytes)\n' "$app" "$(stat -c %s "$app/eboot.bin")"
