#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
repo=${1:?the repository}; driver=${2:?the folder with the driver checkouts}; out=${3:?where the licences go}; downloads=${4:?the downloads of the helper}
rex="$repo/thirdparty/rexglue"; parts="$rex/thirdparty"; upscalers="$repo/src/mantra_renderer/shaders"
mkdir -p "$out"
while read -r name file; do
    [ -s "$file" ] || { echo "no licence for $name at $file" >&2; exit 1; }
    cp "$file" "$out/$name.txt"
done <<LIST
Asuras-Wrath-Recompiled $repo/LICENSE
ReXGlue $rex/LICENSE
PS5_Vulkan $driver/PS5_Vulkan/LICENSE
PS5-payload-SDK $driver/PS5_PayloadSDK/LICENSE
Mesa $driver/PS5_Mesa/licenses/MIT
Mesa-Apache-2.0 $driver/PS5_Mesa/licenses/Apache-2.0
Mesa-BSL-1.0 $driver/PS5_Mesa/licenses/BSL-1.0
Mesa-SGI-B-2.0 $driver/PS5_Mesa/licenses/SGI-B-2.0
LLVM /usr/share/licenses/llvm/LICENSE
zlib $driver/PS5_Vulkan/.deps/native/zlib/zlib-1.3.2/LICENSE
Mbed-TLS $downloads/mbedtls-3.6.8/LICENSE
Mozilla-certificate-list $repo/ps5/installer/update/MPL-2.0.txt
XenosRecomp $repo/thirdparty/XenosRecomp/LICENSE.md
smol-v $repo/thirdparty/XenosRecomp/thirdparty/smol-v/license.txt
zstd $repo/thirdparty/XenosRecomp/thirdparty/zstd/LICENSE
FFmpeg $parts/FFmpeg/LICENSE.md
FFmpeg-LGPL-2.1 $parts/FFmpeg/COPYING.LGPLv2.1
libmspack $parts/libmspack/libmspack/COPYING.LIB
SDL $parts/sdl3/LICENSE.txt
HIDAPI $parts/sdl3/src/hidapi/LICENSE-bsd.txt
Dear-ImGui $parts/imgui/LICENSE.txt
fmt $parts/fmt/LICENSE
spdlog $parts/spdlog/LICENSE
xxHash $parts/xxHash/LICENSE
tomlplusplus $parts/tomlplusplus/LICENSE
CLI11 $parts/cli11/LICENSE
SIMDe $parts/simde/COPYING
utfcpp $parts/utfcpp/LICENSE
o1heap $parts/o1heap/LICENSE
aes_128 $parts/aes_128/LICENSE
des $parts/crypto/des/LICENSE
glslang $parts/glslang/LICENSE.txt
SPIRV-Tools $parts/spirv-tools/LICENSE
SPIRV-Headers $parts/spirv-headers/LICENSE
Vulkan-Headers $parts/vulkan-headers/LICENSE.md
Vulkan-Memory-Allocator $parts/vulkan-memory-allocator/LICENSE.txt
AMD-FSR-1 $upscalers/fsr1/LICENSE.txt
NVIDIA-Image-Scaling $upscalers/nis/LICENSE.txt
Snapdragon-GSR $upscalers/sgsr/LICENSE.txt
Real-ESRGAN $repo/ps5/shell/models/LICENSE
Inter-typeface $repo/ps5/themes/asura/OFL.txt
LIST
