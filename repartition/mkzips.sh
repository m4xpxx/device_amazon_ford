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
if [ -z "$BIN" ]; then
    # no soong build yet: fall back to the checked-in binary, rebuilt by
    # repartition/prebuilt/build.sh. Note that nothing keeps it in step with
    # austin_repart.c, so this is a convenience, not a substitute for a build.
    BIN=$HERE/prebuilt/austin_repart
    [ -x "$BIN" ] || { echo "austin_repart not built: run 'm austin_repart' first" >&2; exit 1; }
    echo "using the checked-in prebuilt $BIN" >&2
    echo "  (rebuild with repartition/prebuilt/build.sh if the source changed)" >&2
fi
if command -v file >/dev/null 2>&1; then
    file "$BIN" | grep -q "ARM.*statically linked" || { echo "$BIN is not a static ARM binary" >&2; exit 1; }
else
    # 'file' is not on every build host; read the ELF headers directly.
    python3 - "$BIN" <<'PY' || exit 1
import struct, sys
d = open(sys.argv[1], 'rb').read()
if d[:4] != b'\x7fELF' or d[4] != 1 or struct.unpack_from('<H', d, 18)[0] != 40:
    sys.exit(f"E: {sys.argv[1]} is not an ELF32 ARM binary")
n_ph = struct.unpack_from('<H', d, 44)[0]
ph_off = struct.unpack_from('<I', d, 28)[0]
types = [struct.unpack_from('<I', d, ph_off + i * 32)[0] for i in range(n_ph)]
if 3 in types or 2 in types:
    sys.exit(f"E: {sys.argv[1]} is dynamically linked")
PY
fi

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
