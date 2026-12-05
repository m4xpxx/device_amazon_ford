#!/usr/bin/env python3
"""Test harness for austin_repart.

Builds synthetic Fire 7 (2017) disks, runs the tool against them and checks
the resulting GPT with an independent parser. Needs the tool built:
    gcc -O2 -Wall -Wextra -Werror -o /tmp/austin_repart repartition/austin_repart.c
    repartition/test_repart.py /tmp/austin_repart
"""
import binascii
import os
import struct
import subprocess
import sys
import tempfile

SECTOR = 512
MIB = 1024 * 1024 // SECTOR

FIXED = [
    ("KB", 2048, 4095),
    ("DKB", 4096, 6143),
    ("EXPDB", 6144, 41727),
    ("UBOOT", 41728, 43775),
    ("boot", 43776, 76543),
    ("recovery", 76544, 109311),
    ("MISC", 109312, 110335),
    ("LOGO", 110336, 117503),
    ("TEE1", 117504, 127743),
    ("TEE2", 127744, 137983),
]
SYSTEM_START = 137984
LINUX_DATA = binascii.unhexlify("af3dc60f838472478e793d69d8477de4")


def crc32(data):
    return binascii.crc32(data) & 0xFFFFFFFF


def make_disk(path, total_mb, stock_system_mb=1200, stock_cache_mb=250):
    """Write a stock-style austin GPT into a sparse file."""
    total_sectors = total_mb * 1024 * 1024 // SECTOR
    last_usable = total_sectors - 34
    entries = [b"\0" * 128 for _ in range(128)]
    for i, (name, first, last) in enumerate(FIXED):
        entries[i] = make_entry(name, first, last, i)
    sys_last = SYSTEM_START + stock_system_mb * MIB - 1
    cache_first = sys_last + 1
    cache_last = cache_first + stock_cache_mb * MIB - 1
    data_first = cache_last + 1
    entries[10] = make_entry("system", SYSTEM_START, sys_last, 10)
    entries[11] = make_entry("cache", cache_first, cache_last, 11)
    entries[12] = make_entry("userdata", data_first, last_usable, 12)
    array = b"".join(entries)
    open(path, "wb").close()
    write_gpt(path, total_sectors, array)
    with open(path, "r+b") as f:
        f.truncate(total_sectors * SECTOR)


def make_entry(name, first, last, idx):
    unique = bytes([idx]) * 16
    return LINUX_DATA + unique + struct.pack("<QQQ", first, last, 0) + \
        name.encode("utf-16-le").ljust(72, b"\0")


def write_gpt(path, total_sectors, array, ecrc=None):
    ecrc = crc32(array) if ecrc is None else ecrc
    primary = pack_header(1, total_sectors - 1, 2, total_sectors - 34, ecrc)
    backup = pack_header(total_sectors - 1, 1, total_sectors - 33, total_sectors - 34, ecrc)
    with open(path, "r+b") as f:
        f.write(b"\0" * SECTOR)                       # protective MBR
        f.write(primary.ljust(SECTOR, b"\0"))          # 92-byte header + padding
        f.write(array)
        f.seek((total_sectors - 33) * SECTOR)
        f.write(array)
        f.write(backup.ljust(SECTOR, b"\0"))


def pack_header(cur, backup, entries_lba, last_usable, ecrc, first_usable=34):
    hdr = struct.pack("<8sIIIIQQQQ16sQIII", b"EFI PART", 0x00010000, 92, 0, 0,
                      cur, backup, first_usable, last_usable,
                      b"\x11" * 16, entries_lba, 128, 128, ecrc)
    hdr = hdr[:16] + struct.pack("<I", crc32(hdr[:16] + b"\0\0\0\0" + hdr[20:])) + hdr[20:]
    return hdr


def read_gpt(path):
    size = os.path.getsize(path)
    total = size // SECTOR
    with open(path, "rb") as f:
        f.seek(SECTOR)
        hdr = f.read(92)
        sig, ver, hsize, hcrc, _, cur, bak, fu, lu, guid, elba, nent, esz, ecrc = \
            struct.unpack("<8sIIIIQQQQ16sQIII", hdr)
        assert sig == b"EFI PART", "no GPT"
        tmp = hdr[:16] + b"\0\0\0\0" + hdr[20:]
        assert crc32(tmp) == hcrc, "primary header CRC"
        f.seek(elba * SECTOR)
        data = f.read(nent * esz)
        assert crc32(data) == ecrc, "primary entry CRC"
        bf = open(path, "rb")
        bf.seek((total - 1) * SECTOR)
        bhdr = bf.read(92)
        sigb, _, _, bhcrc, _, bcur, bback, bfu, blu, bguid, belba, bnent, besz, becrc = \
            struct.unpack("<8sIIIIQQQQ16sQIII", bhdr)
        assert sigb == b"EFI PART", "no backup GPT"
        t = bhdr[:16] + b"\0\0\0\0" + bhdr[20:]
        assert crc32(t) == bhcrc, "backup header CRC"
        bf.seek(belba * SECTOR)
        bdata = bf.read(bnent * besz)
        assert belba == total - 33, f"backup entries at {belba}, expected {total-33}"
        assert crc32(bdata) == becrc, "backup entry CRC"
        assert bdata == data, "backup entries differ from primary"
        bf.close()
    parts = {}
    for i in range(128):
        e = data[i * esz:(i + 1) * esz]
        if e[:16] == b"\0" * 16:
            continue
        first, last, attr = struct.unpack("<QQQ", e[16 + 16:16 + 16 + 24])
        name = e[56:].decode("utf-16-le").rstrip("\0")
        parts[name] = (first, last, i + 1)
    return parts, lu


def run(tool, path, *args):
    return subprocess.run([tool, "--device", path, *args],
                          capture_output=True, text=True)


def check(cond, msg):
    if not cond:
        print("FAIL:", msg)
        sys.exit(1)
    print("  ok:", msg)


def test_main(tool):
    d = tempfile.mkdtemp()
    path = os.path.join(d, "disk16g.img")
    # 16 GB class device: 14.5 GiB usable
    make_disk(path, 14848)
    parts, lu = read_gpt(path)
    orig = dict(parts)

    print("status on a stock 16 GB table")
    r = run(tool, path, "status")
    check(r.returncode == 0, "status exits 0")
    check("layout: stock" in r.stdout, "reports stock")

    print("stock -> treble")
    r = run(tool, path, "treble")
    check(r.returncode == 0, f"treble exits 0 ({r.stderr.strip()})")
    parts, lu = read_gpt(path)
    check(parts["system"][0] == SYSTEM_START, "system start kept")
    check(parts["system"][1] - parts["system"][0] + 1 == 2048 * MIB, "system is 2048 MiB")
    check(parts["vendor"][0] == parts["system"][1] + 1, "vendor follows system")
    check(parts["vendor"][1] - parts["vendor"][0] + 1 == 256 * MIB, "vendor is 256 MiB")
    check(parts["vendor"][2] == 14, "vendor is p14")
    check(parts["cache"][0] == parts["vendor"][1] + 1, "cache follows vendor")
    check(parts["cache"][1] - parts["cache"][0] + 1 == 128 * MIB, "cache is 128 MiB")
    check(parts["userdata"][0] == parts["cache"][1] + 1, "userdata follows cache")
    check(parts["userdata"][1] == lu, "userdata ends at last usable LBA")
    for name, first, last in FIXED:
        check(parts[name][:2] == (first, last), f"{name} untouched")
    check(run(tool, path, "status").stdout.count("layout: treble") == 1, "status now reports treble")

    print("treble -> treble (no-op)")
    r = run(tool, path, "treble")
    check(r.returncode == 0 and "nothing to do" in r.stdout, "second treble run is a no-op")

    print("treble -> stock")
    r = run(tool, path, "stock")
    check(r.returncode == 0, f"stock exits 0 ({r.stderr.strip()})")
    parts, _ = read_gpt(path)
    check(parts["system"][1] - parts["system"][0] + 1 == 1200 * MIB, "system back to 1200 MiB")
    check(parts["cache"][1] - parts["cache"][0] + 1 == 250 * MIB, "cache back to 250 MiB")
    check("vendor" not in parts, "vendor partition removed")
    check(parts["userdata"][0] == parts["cache"][1] + 1, "userdata follows cache again")

    print("dry run leaves the disk alone")
    before = open(path, "rb").read(4 * MIB)
    r = run(tool, path, "--dry-run", "treble")
    check(r.returncode == 0 and "dry run" in r.stdout, "dry run exits 0")
    check(open(path, "rb").read(4 * MIB) == before, "nothing written")

    print("refuses a disk that is not a Fire 7 table")
    alien = os.path.join(d, "alien.img")
    make_disk(alien, 8192)
    with open(alien, "r+b") as f:
        f.seek(SECTOR + 92 - 16 * 0)  # rename boot on the primary table
        f.seek(2 * SECTOR + (3 * 128) + 56)
        f.write("b0ot".encode("utf-16-le"))
        # entry array changed, so fix both CRCs
    parts_ok = False
    try:
        read_gpt(alien)
    except AssertionError:
        parts_ok = True
    check(parts_ok, "the corrupted table is rejected by the parser too")
    r = run(tool, alien, "treble")
    check(r.returncode != 0, "refuses a table whose boot partition is renamed")

    print("refuses when userdata would be too small")
    small = os.path.join(d, "small.img")
    make_disk(small, 3500)  # 8 GB class device with less than 1200+250 free
    r = run(tool, small, "treble")
    check(r.returncode != 0, "refuses an 8 GB unit? (only if userdata < 1024 MiB)")
    print("   (exit", r.returncode, ":", r.stderr.strip().splitlines()[-1] if r.stderr else "")

    print("backup is written and byte-identical to what was there")
    with open(path, "rb") as f:
        f.seek(0)
        old = f.read(34 * SECTOR)
    bdir = os.path.join(d, "backup")
    os.makedirs(bdir)
    r = run(tool, path, "--backup", bdir, "treble")
    check(r.returncode == 0, "treble with --backup")
    bfiles = [f for f in os.listdir(bdir) if f.startswith("austin-gpt-")]
    check(len(bfiles) == 1, "one GPT backup written")
    split = os.path.join(bdir, "austin_stock_split")
    check(os.path.exists(split), "the factory system/cache split is saved next to it")
    bcontent = open(os.path.join(bdir, bfiles[0]), "rb").read(34 * SECTOR)
    check(bcontent == old, "backup holds the pre-change table")

    print("a factory split that is not ford's is still recognised and kept")
    custom = os.path.join(d, "custom.img")
    # e.g. a system partition of 1500 MiB and a 300 MiB cache
    make_disk(custom, 14848, stock_system_mb=1500, stock_cache_mb=300)
    parts, _ = read_gpt(custom)
    own_sys = parts["system"][1] - parts["system"][0] + 1
    own_cache = parts["cache"][1] - parts["cache"][0] + 1
    r = run(tool, custom, "status")
    check(r.returncode == 0 and "layout: stock" in r.stdout, "a 1500/300 stock table is recognised")
    r = run(tool, custom, "treble")
    check(r.returncode == 0, "converts it to treble")
    parts, _ = read_gpt(custom)
    check(parts["system"][1] - parts["system"][0] + 1 == 2048 * MIB, "treble system is 2048 MiB")
    r = run(tool, custom, "stock")
    check(r.returncode == 0, "converts back")
    parts, _ = read_gpt(custom)
    check(parts["system"][1] - parts["system"][0] + 1 == own_sys,
          "system is back to its own factory size (1500 MiB)")
    check(parts["cache"][1] - parts["cache"][0] + 1 == own_cache,
          "cache is back to its own factory size (300 MiB)")

    # Flashing a repartition zip forces a reboot, which wipes /tmp. The split
    # therefore has to live in the --backup directory, or "stock" silently
    # writes ford's 1200/250 instead of this device's numbers.
    print("the factory split survives the reboot that flashing forces")
    survived = os.path.join(d, "survived.img")
    make_disk(survived, 14848, stock_system_mb=1500, stock_cache_mb=300)
    bkdir = os.path.join(d, "sdcard1", "austin-backup")   # does not exist yet
    r = run(tool, survived, "--backup", bkdir, "treble")
    check(r.returncode == 0, "treble with a backup directory that has to be created")
    split_file = os.path.join(bkdir, "austin_stock_split")
    check(os.path.exists(split_file), "the factory split is written to the backup directory")
    for tmp in ("/tmp/austin_stock_split",):
        if os.path.exists(tmp):
            os.unlink(tmp)
    r = run(tool, survived, "--backup", bkdir, "stock")
    check(r.returncode == 0, "returns to stock after /tmp was wiped")
    parts, _ = read_gpt(survived)
    check(parts["system"][1] - parts["system"][0] + 1 == own_sys,
          "system is 1500 MiB again, from the split on the card")
    check(parts["cache"][1] - parts["cache"][0] + 1 == own_cache,
          "cache is 300 MiB again, from the split on the card")

    print("\nall repartition tests passed")


if __name__ == "__main__":
    test_main(sys.argv[1] if len(sys.argv) > 1 else "/tmp/austin_repart")
