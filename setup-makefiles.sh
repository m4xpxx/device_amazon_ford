#!/bin/bash
#
# Check that device/amazon/austin/proprietary/ and austin-vendor.mk agree.
#
# The device blobs are shipped inside this repository (see austin-vendor.mk),
# so there is no generated vendor/amazon/austin tree to create and this script
# does not write anything. It fails if proprietary-files.txt lists a file that
# is not in proprietary/, if a file in proprietary/ is not installed by
# austin-vendor.mk, or if two copy entries share a destination.
#
# Copyright (C) 2026 The LineageOS Project
# SPDX-License-Identifier: Apache-2.0

set -e
MY_DIR=$(cd "${BASH_SOURCE%/*}" && pwd)

fail=0

listed=$(grep -v '^#' "$MY_DIR/proprietary-files.txt" | grep -v '^$' | sort)
have=$(cd "$MY_DIR/proprietary" && find . -type f | sed 's|^\./||' | sort)
installed=$(grep -o 'device/amazon/austin/proprietary/[^:]*:' "$MY_DIR/austin-vendor.mk" |
            sed 's|device/amazon/austin/proprietary/||; s|:$||' | sort)

echo "proprietary-files.txt lists $(echo "$listed" | wc -l) file(s)"
echo "proprietary/ has        $(echo "$have" | wc -l) file(s)"
echo "austin-vendor.mk        $(echo "$installed" | wc -l) entry(ies)"

if ! diff <(echo "$listed") <(echo "$have") >/dev/null; then
    echo "proprietary-files.txt and proprietary/ disagree:" >&2
    diff <(echo "$listed") <(echo "$have") >&2 || true
    fail=1
fi
if ! diff <(echo "$listed") <(echo "$installed") >/dev/null; then
    echo "austin-vendor.mk does not install exactly what is listed:" >&2
    diff <(echo "$listed") <(echo "$installed") >&2 || true
    fail=1
fi

dups=$(grep -o 'proprietary/[^:]*:\([^ ]*\)' "$MY_DIR/austin-vendor.mk" | cut -d: -f2 |
       sort | uniq -d)
if [ -n "$dups" ]; then
    echo "two copy entries write the same destination:" >&2
    echo "$dups" >&2
    fail=1
fi

[ $fail -eq 0 ] && echo "all consistent"
exit $fail
