#!/bin/sh
# Report what the build and the tests need and whether it is in place.
# Run it as "make doctor", which passes the paths the build would use.
. tools/toolchain.env
failed=0

ok() { printf '  ok       %s\n' "$1"; }
missing() { printf '  MISSING  %s\n           %s\n' "$1" "$2"; failed=1; }
optional() { printf '  absent   %s\n           %s\n' "$1" "$2"; }

sha256() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | cut -c1-64
    else
        shasum -a 256 "$1" | cut -c1-64
    fi
}

setup='Run tools/setup.sh, or tools/setup.ps1 on Windows.'
lib=$F5_SDK/chip/B80/drivers/lib/libdriver_b80.a
calibration=$F5_SDK/demo/vendor/common/B80/calibration/calibration.h

echo "To build:"
if [ ! -f "$lib" ]; then
    missing "Telink SDK $F5_SDK_VERSION in $F5_SDK" "$setup Or set F5_SDK to an existing copy."
elif [ "$(sha256 "$lib")" != "$F5_SDK_LIB_SHA256" ]; then
    missing "Telink SDK $F5_SDK_VERSION in $F5_SDK" "It holds a different SDK version: libdriver_b80.a does not match."
elif ! grep -q '^#define PACKAGE_TYPE[[:space:]]*FLASH_PACKAGE' "$calibration"; then
    missing "SDK built for the flash package" "Set PACKAGE_TYPE to FLASH_PACKAGE in $calibration"
else
    ok "Telink SDK $F5_SDK_VERSION in $F5_SDK"
fi

if version=$("${CROSS}gcc" -dumpversion 2>/dev/null); then
    ok "tc32-elf-gcc $version in $F5_BIN"
else
    missing "tc32-elf-gcc in $F5_BIN" "$setup Or set F5_BIN to the directory that holds it."
fi

if "$HOSTCC" --version >/dev/null 2>&1; then
    ok "host C compiler: $HOSTCC"
else
    missing "host C compiler: $HOSTCC" "Install one, or pass HOSTCC=. It builds tools/image-crc.c."
fi

# main/Makefile looks in the same two places.
echo "To build the main MCU's firmware:"
for part in gcc12/bin/arm-none-eabi-gcc EasyFlash/easyflash STM32F10x/Libraries; do
    if [ -e "$F5_TOOLS/$part" ]; then
        ok "${part%%/*} in $F5_TOOLS"
    elif [ -e "../$part" ]; then
        ok "${part%%/*} next to the checkout"
    else
        optional "${part%%/*} in $F5_TOOLS" "Run tools/setup.sh. It needs Linux x86-64; on Windows use WSL."
    fi
done

echo "To run the tests and the linter:"
if ! "$PYTHON" -c 'import sys; sys.exit(sys.version_info < (3, 10))' 2>/dev/null; then
    optional "Python 3.10 or later: $PYTHON" "Install it, or pass PYTHON=. make verify and the check targets need it."
else
    ok "$("$PYTHON" --version 2>&1): $PYTHON"
    if "$PYTHON" -c 'import capstone, unicorn' 2>/dev/null; then
        ok "capstone and unicorn"
    else
        optional "capstone and unicorn" "Run make venv. The check targets need them."
    fi
fi
if "$CLANG_TIDY" --version >/dev/null 2>&1; then
    ok "clang-tidy: $CLANG_TIDY"
else
    optional "clang-tidy: $CLANG_TIDY" "Install it, or pass CLANG_TIDY=. make lint needs it."
fi
if "$CLANG_FORMAT" --version 2>/dev/null | grep -qwF "$F5_CLANG_FORMAT_VERSION"; then
    ok "clang-format $F5_CLANG_FORMAT_VERSION: $CLANG_FORMAT"
else
    optional "clang-format $F5_CLANG_FORMAT_VERSION: $CLANG_FORMAT" "Run make venv. make format needs it."
fi

exit $failed
