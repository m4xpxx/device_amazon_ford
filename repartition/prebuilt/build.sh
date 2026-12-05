#!/bin/bash
# Rebuild repartition/prebuilt/austin_repart from repartition/austin_repart.c.
#
# The checked-in binary is there so the tool can be copied to a device (or into
# a zip) without a full LineageOS checkout. TWRP on austin has no dynamic loader
# configured for a custom binary, so this has to be *statically* linked; the
# script verifies that and refuses to leave a dynamic binary behind.
#
#   ./repartition/prebuilt/build.sh          # uses zig (fetched into a venv)
#   CC=arm-linux-gnueabihf-gcc ./repartition/prebuilt/build.sh
#
# Zig is the default because it needs nothing installed:
#   python3 -m venv /tmp/zig && /tmp/zig/bin/pip install ziglang
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/../austin_repart.c
OUT=$HERE/austin_repart

# MT8127 in the Fire 7 (2017) is a Cortex-A7: armv7-a with NEON/VFPv4.
TARGET_CPU=cortex_a7

if [ -n "$CC" ]; then
    echo "using $CC"
    "$CC" -O2 -static -Wall -Wextra -Werror -D_FILE_OFFSET_BITS=64 \
        -o "$OUT" "$SRC"
else
    ZIG=${ZIG:-zig}
    if ! command -v "$ZIG" >/dev/null 2>&1; then
        echo "zig not found; set ZIG=/path/to/zig, or CC=<arm cross gcc>" >&2
        exit 1
    fi
    echo "using $ZIG"
    # arm-linux-musleabihf is the only zig target that gives a static binary:
    # arm-linux-androideabi has no libc for zig and arm-linux-gnueabihf
    # requires dynamic linking, so both fail on a tool that must be static.
    "$ZIG" cc -target arm-linux-musleabihf -mcpu=$TARGET_CPU -Os -static \
        -Wall -Wextra -Werror -D_FILE_OFFSET_BITS=64 \
        -o "$OUT" "$SRC"
fi
chmod 0755 "$OUT"

# Verify it is what TWRP needs before anyone finds out the hard way.
python3 - "$OUT" <<'PY'
import struct, sys
path = sys.argv[1]
d = open(path, 'rb').read()
fail = []
if d[:4] != b'\x7fELF':
    fail.append('not an ELF file')
if d[4] != 1:
    fail.append('not ELF32 (a 64-bit binary will not run on austin)')
if struct.unpack_from('<H', d, 18)[0] != 40:
    fail.append('not ARM')
n_ph = struct.unpack_from('<H', d, 44)[0]
ph_off = struct.unpack_from('<I', d, 28)[0]
types = [struct.unpack_from('<I', d, ph_off + i * 32)[0] for i in range(n_ph)]
if 3 in types:
    fail.append('has a PT_INTERP segment (dynamically linked)')
if 2 in types:
    fail.append('has a PT_DYNAMIC segment (dynamically linked)')
if fail:
    print('E: ' + '; '.join(fail), file=sys.stderr)
    sys.exit(1)
print(f'ok: static ELF32 ARM, {len(d)} bytes')
PY
echo "wrote $OUT"
