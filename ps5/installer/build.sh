#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Builds the install helper: build.sh OUTPUT DOWNLOADS OBJECTS [compiler flags]
# CXX, CC and AR choose the toolchain. EXTRA_CERTIFICATES adds a file of trusted certificates.
set -euo pipefail
output=${1:?the finished helper}; downloads=${2:?where downloads are kept}; objects=${3:?where objects go}; shift 3
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
: "${CXX:=clang++}" "${CC:=clang}" "${AR:=llvm-ar}"
mbedtls=mbedtls-3.6.8
mbedtls_sha256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
zlib=zlib-1.3.2
zlib_sha256=bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16
certificates=cacert-2026-12-03.pem
certificates_sha256=e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12

download() {
    local file=$1 address=$2 sha256=$3
    [ -f "$downloads/$file" ] && return
    curl -sSfL -o "$downloads/$file.part" "$address"
    echo "$sha256  $downloads/$file.part" | sha256sum -c --quiet
    mv "$downloads/$file.part" "$downloads/$file"
}
mkdir -p "$downloads" "$objects"
download "$mbedtls.tar.bz2" "https://github.com/Mbed-TLS/mbedtls/releases/download/$mbedtls/$mbedtls.tar.bz2" "$mbedtls_sha256"
download "$zlib.tar.gz" "https://github.com/madler/zlib/releases/download/v${zlib#zlib-}/$zlib.tar.gz" "$zlib_sha256"
download "$certificates" "https://curl.se/ca/$certificates" "$certificates_sha256"
[ -d "$downloads/$mbedtls" ] || tar -C "$downloads" -xjf "$downloads/$mbedtls.tar.bz2"
[ -d "$downloads/$zlib" ] || tar -C "$downloads" -xzf "$downloads/$zlib.tar.gz"
cat "$downloads/$certificates" ${EXTRA_CERTIFICATES:+"$EXTRA_CERTIFICATES"} > "$objects/certificates.pem"

common=(-O2 -ffunction-sections -fdata-sections "-ffile-prefix-map=$here/=ps5/" "-ffile-prefix-map=$downloads/=" \
    "-I$downloads/$mbedtls/include" "-I$downloads/$zlib" '-DMBEDTLS_USER_CONFIG_FILE="mbedtls_user_config.h"' "-I$here/installer/update")
library="$objects/libparts.a"
settings="$objects/libparts.settings"
wanted=$(printf '%s\n' "${common[@]}" "$CC" "$mbedtls" "$zlib"; cat "$here/installer/update/mbedtls_user_config.h")
if [ ! -f "$library" ] || [ "$(cat "$settings" 2>/dev/null)" != "$wanted" ]; then
    rm -rf "$objects/parts" "$library"; mkdir -p "$objects/parts"
    printf '%s\n' "$downloads/$mbedtls"/library/*.c "$downloads/$zlib"/{adler32,crc32,inflate,inffast,inftrees,zutil}.c |
        CC="$CC" OBJECTS="$objects/parts" xargs -P "$(nproc)" -I{} bash -c \
            'file=$1; shift; "$CC" "$@" -w -c "$file" -o "$OBJECTS/$(basename "$file" .c).o"' _ {} "${common[@]}"
    "$AR" rcs "$library" "$objects"/parts/*.o
    printf '%s\n' "$wanted" > "$settings"
fi
"$CXX" -std=c++20 -Wall -Wextra -Wshadow "${common[@]}" "-DRECOMP_CERTIFICATES=\"$objects/certificates.pem\"" "$@" "-I$here" \
    "$here"/installer/*.cpp "$here"/installer/update/*.cpp "$here"/common/*.cpp "$library" -o "$output" -lpthread -Wl,--gc-sections
