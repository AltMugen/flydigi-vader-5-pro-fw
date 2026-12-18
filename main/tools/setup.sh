#!/bin/sh
# Install the pinned ARM build inputs alongside the checkout. Linux x86-64.
set -eu
cd "$(dirname "$0")/../../.."

fetch() {
    dir=$1
    if [ -d "$dir" ]; then
        echo "Using $dir"
        return
    fi
    curl -fL "$2" -o "$dir.tar.gz"
    echo "$3  $dir.tar.gz" | sha256sum -c -
    mkdir "$dir"
    tar -xzf "$dir.tar.gz" -C "$dir" --strip-components=1
}

gcc=https://github.com/xpack-dev-tools/arm-none-eabi-gcc-xpack/releases/download
fetch gcc12 "$gcc/v12.3.1-1.2/xpack-arm-none-eabi-gcc-12.3.1-1.2-linux-x64.tar.gz" \
    771dfb9d10e7339ac40f3a32be9cd287405c537ca0bf16e1dbf6fa6f1fc1dd2a

fetch gcc10 "$gcc/v10.3.1-2.3/xpack-arm-none-eabi-gcc-10.3.1-2.3-linux-x64.tar.gz" \
    559dcf1c2dfddac513110fe23da0ef254032c09967eaa901f075515d51818719

repo=https://codeload.github.com
fetch EasyFlash "$repo/armink/EasyFlash/tar.gz/45d22e238adbabb4a070835fcf0c05673b35ec71" \
    bf5909d9714aa15f039a8680059969000d221a482a70c29380fd9187f4892189
fetch STM32F10x "$repo/shenyiqun/STM32F10x_StdPeriph_Lib_V3.5.0/tar.gz/5be388fd481f7d05cadccbf29426b31629513045" \
    05fb048f51cbcb124cbc034c13d60c897a7a506bd54b1fdd7846a31d4489704d
