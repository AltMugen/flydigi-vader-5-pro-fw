#!/bin/sh
# Replay only the explicitly tested record-parse fixture in a disposable copy.
# External authorized stock reference + oracle are required, not shipped here.
set -eu
: "${SI_AUDIT_DIR:?Point to an authorized SI static-audit workspace}"
: "${PI32_CLANG:?Set PI32_CLANG to a pinned PI32v2 compiler}"
here=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
source_audit=$(CDPATH= cd -- "$SI_AUDIT_DIR" && pwd)
[ -f "$source_audit/matching-dot/native-pass66/batch66.py" ] || { echo "Missing independent external oracle" >&2; exit 2; }
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT HUP INT TERM
mkdir -p "$work/si-static-audit/matching-dot"
for entry in "$source_audit"/*; do
    name=${entry##*/}; [ "$name" = matching-dot ] && continue
    ln -s "$entry" "$work/si-static-audit/$name"
done
for entry in "$source_audit/matching-dot"/*; do
    name=${entry##*/}; [ "$name" = controller-native ] && continue
    ln -s "$entry" "$work/si-static-audit/matching-dot/$name"
done
stage="$work/si-static-audit/matching-dot/controller-native"
mkdir -p "$stage"
for unit in typed-controller-pass221/controller_command_scope_native typed-controller-pass246/record_parse_native; do
    mkdir -p "$stage/$(dirname "$unit")"
    cp "$here/typed/$unit.c" "$stage/$unit.c"
    "$PI32_CLANG" -target pi32v2 -mcpu=r3 -Oz -std=c11 -ffreestanding -fno-builtin -fno-lto -ffunction-sections -fdata-sections -fno-strict-aliasing -c "$stage/$unit.c" -o "$stage/$unit.o"
done
cp "$here/typed-fixtures/record_parse_native_behavior.py" "$stage/"
cd "$stage"
export PYTHONDONTWRITEBYTECODE=1
ulimit -v 1048576
python3 -B record_parse_native_behavior.py
