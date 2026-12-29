#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# From holdmysocks/mcla-recomp (GPL-3.0), modified
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo=$(cd -- "$here/../.." && pwd)
driver=${PS5_VULKAN:-/root/ps5vk/PS5_Vulkan}
sdk="$driver/.deps/native/ps5-payload-sdk"
rex="$repo/thirdparty/rexglue"
build=${ASURA_BUILD:-/root/asura/build-ps5}
libs="$rex/out/ps5-amd64"
work=${ASURA_WORK:-/root/asura/game-ps5}
title=${TITLE:-PPSA43817}
jobs=${JOBS:-$(nproc)}
name_shown=${ASURA_TITLE_NAME:-"Asura's Wrath"}
cxx="$sdk/bin/prospero-clang++"
generated="$repo/generated/default"
mkdir -p "$work/obj"

grep -q 'REX_PLATFORM_PS5' "$generated/asurawrath_pch.h" \
    || { echo "generated/default is not from the patched recompiler; run codegen" >&2; exit 1; }
python3 "$here/../check_link.py" --sources

ninja -C "$build" -t commands rexruntime > "$work/commands.txt"
command=$(grep -m1 'xmemory\.cpp\.o ' "$work/commands.txt")
inherited=$(printf '%s' "$command" | tr ' ' '\n' | grep -E '^(--sysroot=|-D|-I)' | grep -v -E '^-DNDEBUG$' | tr '\n' ' ')
inherited_system=$(printf '%s' "$command" | grep -o -E -- '-isystem [^ ]+' | tr '\n' ' ')
flags="$inherited $inherited_system -march=znver2 -fexperimental-library -O3 -DNDEBUG -std=c++23 -fPIC \
  -mcmodel=large -fno-strict-aliasing -fno-char8_t -ffp-contract=off -g0 -w \
  -ffile-prefix-map=$repo/= -ffile-prefix-map=$build/= \
  -I$repo -I$repo/src -I$generated -I$repo/ps5 -I$repo/tools/mantra_shadergen \
  -I$rex/thirdparty/FFmpeg -I$rex/thirdparty/libmspack/cabextract/mspack"
[ -z "${DEVELOPER_BUILD:-}" ] || flags="$flags -DASURA_DEVELOPER_BUILD"

{ printf '%s\n' "$flags"; "$cxx" --version; } > "$work/flags.new"
if ! cmp -s "$work/flags.new" "$work/flags.txt" 2>/dev/null; then
    rm -f "$work"/obj/*.o "$work"/obj/*.pch
    mv "$work/flags.new" "$work/flags.txt"
fi

pch="$work/obj/asurawrath_pch.h.pch"
if [ ! -e "$pch" ] || [ -n "$(find "$generated" "$rex/include" -name '*.h' -newer "$pch" -print -quit)" ]; then
    echo "precompiling asurawrath_pch.h"
    ( cd "$build" && eval "\"$cxx\" $flags -x c++-header -o \"$pch\" -c \"$generated/asurawrath_pch.h\"" )
    rm -f "$work"/obj/*.o
fi

sources=(
    src/game/{bink_native,button_prompts,camera,cutscene_bars,frame_rate,game_files,game_state}.cpp
    src/game/{graphics_effects,lzx_guard,matinee_curves,package_unpack,scaleform_layout}.cpp
    src/game/{scaleform_pointer,script_frame_scale,skip_intro,spin_wait,translation}.cpp
    src/debug/fault_report.cpp src/input/active_device.cpp src/ui/{fps_counter,translation}.cpp
    src/platform/platform_ps5.cpp tools/mantra_shadergen/xxx_package.cpp
    ps5/common/{add_on_package,disc_image,display_request,file_io,key_value_file,version}.cpp
    ps5/shell/{canvas,ember_field,press_tracker,quick_menu,start_screen,start_screen_pages,theme,upscaler}.cpp
    ps5/game/{controller,crash_reporter,credits,engine_settings,game_overlay,gallery_art}.cpp
    ps5/game/{game_library,game_settings,install_assistant,install_client,launcher_stubs,main,menu_tabs,payload_loader}.cpp
    ps5/game/{save_backup,start_menu,title_app,title_exit,title_log,updater}.cpp
    ps5/textures/texture_packs.cpp
)
[ -z "${DEVELOPER_BUILD:-}" ] || sources+=(ps5/game/{developer_tools,profiler}.cpp)
newest_header=$(find "$repo/src" "$repo/ps5" "$repo/tools/mantra_shadergen" \( -name '*.h' -o -name '*.inc' \) \
    -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
: > "$work/todo.txt"
objects=()
for source in "$generated"/*.cpp; do
    object="$work/obj/gen_$(basename "$source" .cpp).o"
    objects+=("$object")
    [ "$object" -nt "$source" ] || printf '%s\t%s\t%s\n' "$source" "$object" "-include-pch $pch" >> "$work/todo.txt"
done
for name in "${sources[@]}"; do
    source="$repo/$name"
    object="$work/obj/host_$(printf '%s' "${name%.cpp}" | tr '/' '_').o"
    objects+=("$object")
    { [ "$object" -nt "$source" ] && [ "$object" -nt "$newest_header" ]; } \
        || printf '%s\t%s\t%s\n' "$source" "$object" "" >> "$work/todo.txt"
done
count=$(wc -l < "$work/todo.txt")
echo "compiling $count sources with $jobs jobs"
if [ "$count" -gt 0 ]; then
    export cxx flags build
    compile_one() {
        IFS=$'\t' read -r source object extra <<< "$1"
        ( cd "$build" && eval "\"$cxx\" $flags $extra -o \"$object\" -c \"$source\"" ) 2> "$object.log" \
            || { echo "FAILED $source"; head -20 "$object.log"; rm -f "$object"; return 1; }
        rm -f "$object.log"
    }
    export -f compile_one
    nice -n 10 xargs -a "$work/todo.txt" -d '\n' -P "$jobs" -I{} bash -c 'compile_one "$1"' _ {} \
        || { echo "compile failed" >&2; exit 1; }
fi

mantra="$build/src/mantra_renderer/librexgpu-mantra.a"
bink="$build/libasura_bink.a"
runtime="$libs/librexruntime.a"
for library in "$mantra" "$bink" "$runtime"; do
    [ -f "$library" ] || { echo "missing $library" >&2; exit 1; }
done
mapfile -t others < <(ls "$libs"/*.a | grep -v -E '/lib(rexgpu-xenos|rexruntime)\.a$')
whole=(--whole-archive "$mantra" "$runtime" --no-whole-archive)

ASSETS_DIR="$repo/assets" THEME_DIR="$repo/ps5/themes/asura" MODELS_DIR="$repo/ps5/shell/models" \
    ART_DIR="${ART_DIR:-$repo/ps5/art}" OUT_DIR="$work/dist" bash "$here/../title_build.sh" "$title" "$name_shown" \
    "${objects[@]}" --start-group "${whole[@]}" "$bink" "${others[@]}" \
    "$sdk/target/lib/libc++experimental.a" --end-group
