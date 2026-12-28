#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# From holdmysocks/mcla-recomp (GPL-3.0), modified
set -euo pipefail
PATH=/usr/local/sbin:/usr/local/bin:/usr/bin:/usr/bin/site_perl:/usr/bin/vendor_perl:/usr/bin/core_perl
export PATH
usage() {
    cat <<'EOF'
Builds the PS5 title from your own extracted disc. Run as root on Arch Linux.

  ps5/make_ps5.sh [--until STEP] [--jobs N] [--install-packages] [--no-driver] [--developer]

Steps: packages driver source recompiler codegen libraries helper shaders game

  --install-packages  upgrade the system and install what is missing; the first
                      driver build needs it
  --developer         a build that reads /data/asura/env.txt and sends its log to
                      ps5/title_log_client.py

  ASURA_GAME     folder with your extracted disc   (extracted in the repository)
  WORK           checkout and build trees          (/root/asura)
  TITLE          title id                          (PPSA43817)
  ART_DIR        icon0.png, pic0.dds, pic1.dds and optionally snd0.at9 (ps5/art)
  PS5_VULKAN     a finished driver build           (built in /root/ps5vk)
  PAYLOAD_SDK    ps5-payload-sdk with libc++       (/root/ps5sdk/out)
EOF
}
ours=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
work=${WORK:-/root/asura}
title=${TITLE:-PPSA43817}
driver=${PS5_VULKAN:-/root/ps5vk/PS5_Vulkan}
sdk="$driver/.deps/native/ps5-payload-sdk"
repo="$work/asuras-wrath-recomp"
rex="$repo/thirdparty/rexglue"
game=$(realpath -m -- "${ASURA_GAME:-$ours/extracted}")
mcla="$work/mcla-recomp"
declare -A driver_commits=(
    [PS5_Vulkan]=7f492b4c6f67a4e8c8c67a4272cfeef22abea9cc
    [PS5_PayloadSDK]=88d6e41ec7ee7e76d871ff14cd78b5cc4c8e5989
    [PS5_Mesa]=25771336e69cad54f8d8a6dacdfa198fd00cf9a9
)
mcla_commit=bd60b59da2455e7f74e30a3bd339293834ea0340
payload_sdk_commit=ca939c8d983adfce23df9d58d803695452424e3b
asura_commit=36d3c119e66c8cb35b3ee4628142c37dfffd8f67
shaders_sha256=9b4c0ad75968ed777b4706b3571bb78ddf576aa1abe40aa7f6f6bc574cab2b95
xex_sha1=bcaec56eabad135071ee879b4bbcc6aa1e3362b8

steps=(packages driver source recompiler codegen libraries helper shaders game)
until=game no_driver= developer= install_packages= jobs=$(( $(nproc) > 2 ? $(nproc) - 2 : 1 ))
while [ $# -gt 0 ]; do
    case $1 in
        --until) until=$2; shift 2 ;;
        --jobs) jobs=$2; shift 2 ;;
        --developer) developer=1; shift ;;
        --install-packages) install_packages=1; shift ;;
        --no-driver) no_driver=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
done
[[ " ${steps[*]} " == *" $until "* ]] || { echo "no such step: $until" >&2; exit 2; }

logs="$work/logs"
fail() { printf '\nFAILED: %s\n' "$*" >&2; exit 1; }
logged() {
    local name=$1; shift
    "$@" > "$logs/$name.log" 2>&1 || { tail -25 "$logs/$name.log" >&2; fail "$name (full log: $logs/$name.log)"; }
}
begin() { printf '\n==> %s\n' "$1"; }
checkout() {
    local folder=$1 address=$2 commit=$3 name
    name=$(basename "$folder")
    [ -d "$folder/.git" ] || logged "$name-clone" git clone --filter=blob:none "$address" "$folder"
    git -C "$folder" cat-file -e "$commit^{commit}" 2>/dev/null || logged "$name-fetch" git -C "$folder" fetch origin
    git -C "$folder" checkout -qf "$commit" || fail "$name has no commit $commit"
}
finish() { if [ "$1" = "$until" ]; then printf '\nstopped after %s\n' "$1"; exit 0; fi; }

[ "$(id -u)" -eq 0 ] || fail "run as root"
command -v pacman > /dev/null || fail "this needs Arch Linux"
mkdir -p "$logs"

begin packages
packages=(base-devel clang llvm lld cmake ninja git curl rsync python \
    shaderc vulkan-headers wayland wayland-protocols libx11 libxext libxi libxcursor libxrandr libxinerama \
    libxss libxkbcommon libxtst libxfixes libxrender mesa)
if missing=$(pacman -T "${packages[@]}"); then :; elif [ -z "$install_packages" ]; then
    fail "missing packages (--install-packages installs them):" $missing
else
    [ -s /etc/pacman.d/gnupg/trustdb.gpg ] || { logged keys-init pacman-key --init; logged keys pacman-key --populate archlinux; }
    logged packages pacman -Syu --noconfirm --needed "${packages[@]}"
fi
finish packages

begin "driver (about 20 minutes the first time)"
if [ -z "$no_driver" ] && [ ! -f "$driver/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a" ]; then
    [ -z "${PS5_VULKAN:-}" ] || fail "PS5_VULKAN must be a finished driver build; there is none in $driver"
    [ -n "$install_packages" ] || fail "building the driver upgrades the system: add --install-packages"
    mkdir -p /root/ps5vk
    for name in "${!driver_commits[@]}"; do
        checkout "/root/ps5vk/$name" "https://github.com/mihawk-99/$name.git" "${driver_commits[$name]}"
    done
    checkout "$mcla" https://github.com/holdmysocks/mcla-recomp.git "$mcla_commit"
    bash "$mcla/ps5/build_ps5_vulkan_driver.sh" || true
    grep -q "ALL STEPS DONE" /root/ps5vk-arch.log \
        || { tail -25 /root/ps5vk-arch.log >&2; fail "driver (log: /root/ps5vk-arch.log)"; }
fi
[ -f "$sdk/toolchain/prospero.cmake" ] || fail "no PS5 toolchain under $sdk"
if [ -z "$no_driver" ]; then
    mesa="$driver/../PS5_Mesa"
    base=$(grep -oP '^mesa_revision=.*:-\K[0-9a-f]{40}' "$driver/tools/build-radv.sh") || fail "no Mesa revision in $driver"
    patched=$(
        export GIT_INDEX_FILE="$logs/mesa.index"
        rm -f "$GIT_INDEX_FILE"
        git -C "$mesa" read-tree "$base" && git -C "$mesa" apply --cached "$ours/ps5/patches/mesa-ps5.patch" || exit 1
        tree=$(git -C "$mesa" write-tree --missing-ok) || exit 1
        date=$(git -C "$mesa" show -s --format=%cI "$base")
        GIT_AUTHOR_NAME=BlueXan GIT_AUTHOR_EMAIL=bluexan@example.invalid GIT_AUTHOR_DATE="$date" \
        GIT_COMMITTER_NAME=BlueXan GIT_COMMITTER_EMAIL=bluexan@example.invalid GIT_COMMITTER_DATE="$date" \
            git -C "$mesa" commit-tree "$tree" -p "$base" -m "Keep the 120 Hz mode on displays with VRR"
    ) || fail "the driver patch does not apply"
    git -C "$mesa" update-ref refs/heads/asura-ps5 "$patched"
    ( cd "$driver" && PS5_MESA_REVISION="$patched" logged driver-patch bash tools/build-radv.sh release )
fi
echo "smoke test: $driver/dist/PPSA99014"
finish driver

begin source
patches=("$ours/ps5/patches/rexglue-ps5.patch" "$ours/ps5/patches/ffmpeg-ps5.patch")
version=$({ echo "$asura_commit"; cat "${patches[@]}"; } | sha256sum | cut -d' ' -f1)
if [ "$(cat "$repo/.asura-patched" 2>/dev/null)" != "$version" ]; then
    checkout "$repo" https://github.com/PauloUbirajara/asuras-wrath-recomp.git "$asura_commit"
    logged submodules git -C "$repo" submodule update --init --recursive --force
    git -C "$rex" clean -qfd include src
    git -C "$rex/thirdparty/FFmpeg" clean -qfd -- 'config*.h'
    git -C "$rex" apply "${patches[0]}" || fail "the SDK patch does not apply"
    git -C "$rex/thirdparty/FFmpeg" apply "${patches[1]}" || fail "the FFmpeg patch does not apply"
    echo "$version" > "$repo/.asura-patched"
fi
for part in src assets tools; do
    rsync -rc --no-times "$ours/$part/" "$repo/$part/"
done
rsync -rc --delete --no-times "$ours/ps5/" "$repo/ps5/"
rsync -c --no-times "$ours/CMakeLists.txt" "$repo/CMakeLists.txt"
if [ -f "$ours/thirdparty/rexglue/include/rex/ui/surface_ps5.h" ]; then
    for part in src include resources cmake; do
        rsync -rc --no-times "$ours/thirdparty/rexglue/$part/" "$rex/$part/"
    done
    rsync -c --no-times "$ours/thirdparty/rexglue/CMakeLists.txt" "$rex/CMakeLists.txt"
    rsync -c --no-times "$ours/thirdparty/rexglue/thirdparty/FFmpeg"/config*.h "$rex/thirdparty/FFmpeg/"
fi
finish source

begin recompiler
rexglue="$rex/out/linux-amd64/rexglue"
if [ ! -f "$work/build-host/build.ninja" ]; then
    logged recompiler-configure cmake -S "$rex" -B "$work/build-host" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_STANDARD=23 \
        -DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2 \
        -DREXGLUE_USE_VULKAN=ON -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF
fi
logged recompiler-build ninja -C "$work/build-host" -j "$jobs" rexglue
[ -x "$rexglue" ] || fail "no recompiler at $rexglue"
finish recompiler

begin codegen
[ "$(sha1sum "$game/default.xex" | cut -d' ' -f1)" = "$xex_sha1" ] || fail "$game/default.xex is not the supported version"
ln -sfn "$game" "$repo/extracted"
stamp="$repo/generated/default/.ps5-codegen"
if [ ! -f "$stamp" ] || [ -n "$(find "$repo/includes" "$repo/asurawrath_manifest.toml" "$rexglue" -newer "$stamp" -print -quit)" ]; then
    ( cd "$repo" && logged codegen "$rexglue" codegen asurawrath_manifest.toml --ignore-stamp )
    grep -q 'REX_PLATFORM_PS5' "$repo/generated/default/asurawrath_pch.h" || fail "the generated header lacks the PS5 rule"
    touch "$stamp"
fi
finish codegen

begin libraries
build="$work/build-ps5"
SOURCE_DATE_EPOCH=$(git -C "$repo" show -s --format=%ct "$asura_commit")
export SOURCE_DATE_EPOCH
common="-march=znver2 -flto=thin -fno-strict-aliasing -ffp-contract=off -ffile-prefix-map=$repo/= -ffile-prefix-map=$build/="
if [ ! -f "$build/build.ninja" ] || [ "$(cat "$build/.flags" 2>/dev/null)" != "$common" ]; then
    logged ps5-configure cmake -S "$repo" -B "$build" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$sdk/toolchain/prospero.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=23 \
        -DCMAKE_C_FLAGS="$common" -DCMAKE_CXX_FLAGS="$common -fexperimental-library" \
        -DREXGLUE_USE_D3D12=OFF -DREXGLUE_USE_VULKAN=ON -DREXGLUE_ENABLE_TRACY=OFF \
        -DREXGLUE_HOST_TOOL="$rexglue" -DMANTRA_GLSLC="$(command -v glslc)"
    printf '%s' "$common" > "$build/.flags"
fi
logged ps5-libraries ninja -C "$build" -j "$jobs" rexruntime rexgpu-mantra asura_bink
finish libraries

begin helper
payload_sdk=${PAYLOAD_SDK:-/root/ps5sdk/out}
if [ ! -f "$payload_sdk/target/lib/libc++.a" ]; then
    mkdir -p /root/ps5sdk
    checkout /root/ps5sdk/sdk https://github.com/ps5-payload-dev/sdk.git "$payload_sdk_commit"
    logged helper-sdk make -C /root/ps5sdk/sdk DESTDIR="$payload_sdk" install
    ( cd /root/ps5sdk/sdk && PS5_PAYLOAD_SDK="$payload_sdk" logged helper-libcxx bash libcxx.sh )
fi
export HELPER="$work/recomp-installer.elf"
tools="$payload_sdk/bin"
CXX="$tools/prospero-clang++" CC="$tools/prospero-clang" AR="$tools/prospero-ar" logged helper bash "$repo/ps5/installer/build.sh" \
    "$HELPER" "$work/downloads" "$work/helper" '-DRECOMP_JOB_FOLDER="/data/asura/install"'
finish helper

begin "shaders (492 MB to download the first time)"
export SHADERS="$work/shaders/mantra_shaders.mshc"
original="$work/shaders/original.mshc"
if [ ! -f "$original" ]; then
    mkdir -p "$work/shaders"
    logged shaders curl -sSfL -o "$original.part" \
        https://github.com/PauloUbirajara/asuras-wrath-recomp/releases/download/v0.5.1/mantra_shaders.mshc
    echo "$shaders_sha256  $original.part" | sha256sum -c --quiet || fail "the shader cache was not downloaded correctly"
    mv "$original.part" "$original"
fi
stamp="$work/shaders/.smooth-effects"
version=$(cat "$repo"/ps5/shaders/* | sha256sum | cut -d' ' -f1)
if [ ! -f "$SHADERS" ] || [ "$(cat "$stamp" 2>/dev/null)" != "$version" ]; then
    if [ ! -f "$work/build-linux/build.ninja" ]; then
        logged shadergen-configure cmake -S "$repo" -B "$work/build-linux" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
            -DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2 \
            -DASURA_BUILD_SHADERGEN=ON -DREXGLUE_USE_VULKAN=ON -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF
    fi
    logged shadergen-build ninja -C "$work/build-linux" -j "$jobs" mantra_shadergen
    logged smooth-effects python3 "$repo/ps5/shaders/smooth_effects.py" --shadergen "$work/build-linux/mantra_shadergen" \
        --game "$game" --scan-cache "$work/shaders/scan_game.bin" --original "$original" --out "$SHADERS"
    echo "$version" > "$stamp"
fi
finish shaders

begin "game (about 230 files)"
export PS5_VULKAN="$driver" ASURA_BUILD="$build" ASURA_WORK="$work/game-ps5${developer:+-developer}" TITLE="$title" JOBS="$jobs"
export DEVELOPER_BUILD="$developer" DOWNLOADS="$work/downloads"
logged game bash "$repo/ps5/game/build.sh"
app="$ASURA_WORK/dist/$title"
[ -f "$app/eboot.bin" ] || fail "no eboot.bin in $app"
echo "title: $app ($(du -sh "$app" | cut -f1))"
finish game
