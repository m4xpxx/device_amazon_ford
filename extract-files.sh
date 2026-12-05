#!/bin/bash
#
# Refresh device/amazon/austin/proprietary/ from an austin running Fire OS, or
# from an extracted Fire OS dump.
#
#   ./extract-files.sh                     # pull from a device on adb
#   ./extract-files.sh /path/to/dump       # from an unzipped Fire OS image
#
# The dump is expected to have the Fire OS layout (system/lib/libasp.so,
# system/vendor/etc/audio-algorithms/AFE.cfg, ...). The files land in
# proprietary/ with the paths austin-vendor.mk installs them from:
#
#   system/lib/*                  -> proprietary/lib/*
#   system/vendor/<x>             -> proprietary/vendor/<x>
#   system/etc/.tp/*              -> proprietary/etc/.tp/*
#
# This replaces the usual LineageOS setup-makefiles/extract_utils flow on
# purpose: vendor_lineage 18.1 has no build/tools/extract_utils.sh, and the
# generated vendor/amazon/austin tree would collide with this repo's own path
# (repo does not allow nested projects), so the blobs live here and the
# PRODUCT_COPY_FILES list is austin-vendor.mk, which this script does not
# rewrite.
#
# Copyright (C) 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0

set -e

MY_DIR=$(cd "${BASH_SOURCE%/*}" && pwd)
PROPRIETARY=$MY_DIR/proprietary

map_path() {
    case "$1" in
        system/lib/*)                 echo "${1#system/}" ;;
        system/etc/.tp/*)             echo "${1#system/}" ;;
        system/vendor/*)              echo "${1#system/}" ;;
        *)                            return 1 ;;
    esac
}

if [ $# -gt 1 ]; then
    echo "usage: $0 [PATH_TO_FIREOS_DUMP]" >&2
    exit 1
fi

if [ $# -eq 0 ]; then
    command -v adb >/dev/null || { echo "adb not found" >&2; exit 1; }
    adb get-state >/dev/null 2>&1 || { echo "no device on adb" >&2; exit 1; }
    src=adb
else
    src=$1
    [ -d "$src" ] || { echo "$src is not a directory" >&2; exit 1; }
fi

missing=0
while IFS= read -r rel; do
    case "$rel" in ''|'#'*) continue ;; esac
    out=$(map_path "system/$rel") || { echo "unhandled path: $rel" >&2; exit 1; }
    if [ "$src" = adb ]; then
        mkdir -p "$PROPRIETARY/$(dirname "$out")"
        if ! adb pull "system/$rel" "$PROPRIETARY/$out" >/dev/null 2>&1; then
            echo "MISSING on device: system/$rel" >&2
            missing=$((missing + 1))
        fi
    else
        if [ ! -f "$src/system/$rel" ]; then
            echo "MISSING in dump: system/$rel" >&2
            missing=$((missing + 1))
            continue
        fi
        mkdir -p "$PROPRIETARY/$(dirname "$out")"
        cp -f "$src/system/$rel" "$PROPRIETARY/$out"
    fi
done < <(grep -v '^#' "$MY_DIR/proprietary-files.txt" | grep -v '^$')

# every proprietary-files.txt entry must be reachable with map_path
while IFS= read -r rel; do
    case "$rel" in ''|'#'*) continue ;; esac
    map_path "system/$rel" >/dev/null || { echo "unhandled path: $rel" >&2; exit 1; }
done < <(grep -v '^#' "$MY_DIR/proprietary-files.txt" | grep -v '^$')

if [ "$missing" -ne 0 ]; then
    echo "$missing file(s) missing; the existing copies in proprietary/ were kept" >&2
    exit 1
fi
echo "proprietary/ updated"
