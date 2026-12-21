#!/bin/sh
# Build the ELF of the factory image of the main MCU, which the differential
# tests compare with, from the tag main-reconstruction-v1:
#
#   tools/reference.sh work/main-reconstruction-v1.elf
#
# Needs Linux x86-64 and what tools/setup.sh installs. "make diff-main" runs it
# when the ELF is missing. A relative path counts from the root of the checkout.
set -eu
output=$1
cd "$(dirname "$0")/.."
. tools/toolchain.env
tag=main-reconstruction-v1

if ! git rev-parse -q --verify "$tag^{commit}" >/dev/null; then
    echo "No tag $tag here. Fetch it: git fetch origin tag $tag" >&2
    exit 1
fi

# main/Makefile looks in the same two places.
tools=${F5_TOOLS:-work/toolchain}
installed() {
    for dir in "$tools" ..; do
        if [ -d "$dir/$1" ]; then
            (cd "$dir/$1" && pwd)
            return
        fi
    done
    return 1
}
for part in gcc12 EasyFlash STM32F10x; do
    installed "$part" >/dev/null || { echo "No $part in $tools. Run tools/setup.sh" >&2; exit 1; }
done

# The tag has main/driver/aux.c, a name that a Windows drive mounted in WSL
# may refuse, so the sources are unpacked in the system's temporary directory.
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# The tag builds one file with GCC 10. Nothing else needs that compiler, so a
# downloaded one goes away with the temporary directory.
if ! gcc10=$(installed gcc10); then
    echo "Arm GCC 10: downloading"
    curl -fL --retry 3 "$F5_GCC10_URL" -o "$tmp/gcc10.tar.gz"
    echo "$F5_GCC10_SHA256  $tmp/gcc10.tar.gz" | sha256sum -c --quiet -
    gcc10=$tmp/gcc10
    mkdir "$gcc10"
    tar -xzf "$tmp/gcc10.tar.gz" -C "$gcc10" --strip-components=1
fi

git archive -o "$tmp/main.tar" "$tag" main
tar -xf "$tmp/main.tar" -C "$tmp"
# The options and variables of the make that runs this script are not meant for
# the tag's Makefile. verify compares the image with the SHA-256 of the factory
# one.
unset MAKEFLAGS MFLAGS
make -C "$tmp/main" -s -j"$(nproc)" verify OUT=out \
    CROSS="$(installed gcc12)/bin/arm-none-eabi-" MH_CC="$gcc10/bin/arm-none-eabi-gcc" \
    EF_DIR="$(installed EasyFlash)/easyflash" ST_DIR="$(installed STM32F10x)/Libraries"
mkdir -p "$(dirname "$output")"
cp "$tmp/main/out/main.elf" "$output"
echo "Reference: $output"
