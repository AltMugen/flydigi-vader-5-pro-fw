#!/bin/sh
# Run a single independently verified source-only differential family in
# a disposable workspace. The private/stock reference corpus is external.
set -eu
: "${SI_AUDIT_DIR:?Point to the existing external SI static-audit workspace}"
: "${PI32_CLANG:?Set PI32_CLANG to the PI32v2 compiler executable}"
[ "$#" -eq 1 ] || { echo "Usage: $0 FAMILY (e.g. usb_standard)" >&2; exit 2; }
family=$1
case "$family" in *[!a-z_]*|'') echo "Invalid family" >&2; exit 2;; esac
here=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
source_audit=$(CDPATH= cd -- "$SI_AUDIT_DIR" && pwd)
[ -f "$source_audit/matching-dot/native-pass66/batch66.py" ] || { echo "External differential oracle not found" >&2; exit 2; }
[ -f "$here/maintainable_${family}_differential.py" ] || { echo "Unknown family" >&2; exit 2; }
python3 -B - "$here/evidence-summary.json" "$family" <<'PY'
import json,sys
report=json.load(open(sys.argv[1]))
script='maintainable_'+sys.argv[2]+'_differential.py'
if not any(x['script']==script for x in report['natural_source_coverage']['replay_families']):
    raise SystemExit('Family is not in verified PASS177 replay set')
PY
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT HUP INT TERM
mkdir -p "$work/si-static-audit/matching-dot"
for entry in "$source_audit"/*; do
    name=${entry##*/}
    [ "$name" = matching-dot ] && continue
    ln -s "$entry" "$work/si-static-audit/$name"
done
for entry in "$source_audit/matching-dot"/*; do
    name=${entry##*/}
    [ "$name" = controller-native ] && continue
    ln -s "$entry" "$work/si-static-audit/matching-dot/$name"
done
stage="$work/si-static-audit/matching-dot/controller-native"
mkdir -p "$stage"
cp -R "$here/maintainable" "$stage/"
cp "$here"/maintainable_*_differential.py "$here/replay_maintainable_paths.py" "$stage/"
# Source-only build, no linker, no image output.
(cd "$stage" && sh maintainable/compile.sh)
cd "$stage"
# External oracle may need its own decoder/toolchain path configuration.
export PYTHONDONTWRITEBYTECODE=1
ulimit -v 1048576
python3 -B replay_maintainable_paths.py "$family"
