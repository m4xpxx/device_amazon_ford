#!/usr/bin/env python3
"""Test repartition/zip/META-INF/com/google/android/update-binary.

The installer is a TWRP edify-shell script; running it for real needs a device.
This harness rewrites only the handful of recovery interfaces it uses (OUTFD,
getprop, the battery sysfs path, unzip, /dev/block/mmcblk0) and runs the rest of
the script unchanged against a synthetic austin GPT, so the control flow (safety
checks, layout detection, switch, format handling) is the real one.

    python3 repartition/test_installer.py /tmp/austin_repart
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
INSTALLER = os.path.join(HERE, "zip/META-INF/com/google/android/update-binary")


def run(target, disk, tool, tmpdir, device="austin", capacity="80"):
    src = open(INSTALLER).read()
    work = os.path.join(tmpdir, "work")
    ui = os.path.join(tmpdir, "ui.txt")
    open(ui, "w").close()

    subs = [
        ("DISK=/dev/block/mmcblk0", "DISK=%s" % disk),
        ("TMP=/tmp/austin_repart", "TMP=%s" % work),
        ("OUTFD=/proc/self/fd/$2", "OUTFD=%s/ui.txt" % tmpdir),
        ('echo "ui_print $1" > "$OUTFD"', 'echo "ui_print $1" >> "$OUTFD"'),
        ('echo "ui_print" > "$OUTFD"', 'echo "ui_print" >> "$OUTFD"'),
        ("dev=$(getprop ro.product.device)", "dev=%s" % device),
        ('[ -z "$dev" ] && dev=$(getprop ro.build.product)', "true"),
        ('cap=$(cat /sys/class/power_supply/battery/capacity 2>/dev/null)',
         "cap=%s" % capacity),
        ('unzip -o "$ZIPFILE" austin_repart target -d "$TMP" >/dev/null 2>&1 ||\n'
         '    abort "could not unpack the zip"',
         'mkdir -p "$TMP"; cp %s "$TMP/austin_repart"; echo %s > "$TMP/target"' % (tool, target)),
        ('chmod 0755 "$TMP/austin_repart"', "true"),
        # the tool defaults to /dev/block/mmcblk0; point the default at the image
        ('    "$TMP/austin_repart" "$@" > "$TMP/log" 2>&1',
         '    %s --device %s "$@" > "$TMP/log" 2>&1' % (tool, disk)),
        # a regular file is not a block device; the installer checks -b
        ('[ -b "$DISK" ] || abort "$DISK not found"', '[ -f "$DISK" ] || abort "$DISK not found"'),
        # no kernel re-read for a regular file
        ('if grep -q "kernel re-read the partition table" "$TMP/log"; then',
         'if false; then'),
    ]
    for old, new in subs:
        if old not in src:
            raise SystemExit("installer changed, harness needs updating for: %r" % old[:60])
        src = src.replace(old, new)

    # TWRP runs it as /sbin/sh; on a test host use the system shell
    assert src.startswith("#!/sbin/sh\n"), "installer shebang changed"
    src = "#!/bin/sh\n" + src[len("#!/sbin/sh\n"):]

    path = os.path.join(tmpdir, "update-binary")
    with open(path, "w") as f:
        f.write(src)
    os.chmod(path, 0o755)
    r = subprocess.run([path, "3", "/nonexistent.zip"], capture_output=True, text=True)
    text = ""
    if os.path.exists(ui):
        text = open(ui).read()
    return r, text


def expect(r, text, needles):
    ok = True
    combined = text + r.stdout + r.stderr
    for needle in needles:
        if needle not in combined:
            print("  MISSING: %s" % needle)
            ok = False
    return ok


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    tool = sys.argv[1]
    sys.path.insert(0, HERE)
    import test_repart as T

    tmp = tempfile.mkdtemp()
    failures = 0
    try:
        disk = os.path.join(tmp, "disk.img")
        T.make_disk(disk, 14848)

        print("stock austin, treble target")
        r, ui = run("treble", disk, tool, tmp)
        ok = expect(r, ui, [
            "Fire 7 (2017, austin) repartition: treble layout",
            "layout: stock",
            "Switching stock -> treble",
            "ERASES system, cache, data",
            "GPT written and verified: treble",
        ])
        parts, _ = T.read_gpt(disk)
        if "vendor" not in parts:
            print("  FAIL: disk was not converted"); ok = False
        print("  ok" if ok else "  FAILED")
        failures += not ok

        print("now on treble, treble again (no-op path)")
        r, ui = run("treble", disk, tool, tmp)
        ok = expect(r, ui, ["Already on the treble layout."])
        print("  ok" if ok else "  FAILED")
        failures += not ok

        print("wrong device")
        r, ui = run("treble", disk, tool, tmp, device="ford")
        ok = expect(r, ui, ["this is not a Fire 7 2017 (austin)"])
        print("  ok" if ok else "  FAILED")
        failures += not ok

        print("low battery")
        r, ui = run("treble", disk, tool, tmp, capacity="5")
        ok = expect(r, ui, ["charge it to at least 15% first"])
        print("  ok" if ok else "  FAILED")
        failures += not ok
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    print()
    if failures:
        print("%d installer test(s) failed" % failures)
        sys.exit(1)
    print("all installer tests passed")


if __name__ == "__main__":
    main()
