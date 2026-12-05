#!/bin/bash
# Build the TWRP repartition zips for the Fire 7 (2017, austin).
#   1. m austin_repart          (from the top of the source tree, after lunch)
#   2. device/amazon/austin/repartition/mkzips.sh [OUTDIR]
# Produces austin-repartition-treble-<date>.zip and austin-repartition-stock-<date>.zip.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
TOP=$(cd "$HERE/../../../.." && pwd)
OUT=${1:-$TOP/out/target/product/austin}
BIN=$(find "$TOP/out/target/product/austin" \
          "$TOP/out/soong/.intermediates/device/amazon/austin/repartition" \
          -name austin_repart -type f -perm -u+x 2>/dev/null | head -1)
[ -n "$BIN" ] || { echo "austin_repart not built: run 'm austin_repart' first" >&2; exit 1; }
file "$BIN" | grep -q "ARM.*statically linked" || { echo "$BIN is not a static ARM binary" >&2; exit 1; }

DATE=$(date +%Y%m%d)
for target in treble stock; do
    W=$(mktemp -d)
    cp -r "$HERE/zip/META-INF" "$W/"
    cp "$BIN" "$W/austin_repart"
    echo "$target" > "$W/target"
    chmod 0755 "$W/META-INF/com/google/android/update-binary" "$W/austin_repart"
    Z="$OUT/austin-repartition-$target-$DATE.zip"
    rm -f "$Z"
    (cd "$W" && zip -qr9 "$Z" META-INF austin_repart target)
    rm -rf "$W"
    echo "$Z"
done
