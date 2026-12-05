# LineageOS 18.1 for the Amazon Fire 7 (2017, "austin") — PORT, UNTESTED

Unofficial LineageOS 18.1 (Android 11) for the **7th generation Fire 7**
(MediaTek MT8127, Mali-450 MP4, 1 GB RAM, kernel 3.10, 600x1024 panel), ported
from the [device_amazon_ford](https://github.com/Yanny57/device_amazon_ford)
tree for the 5th generation Fire 7 (2015). This is a fork of that tree with the
board-specific pieces switched to austin.

> **Untested port.** Nothing in this tree has booted on an austin yet: it was
> written against the austin GPL kernel source, the austin TWRP device tree, the
> austin Fire OS 5.1.1 system dump and the cm14-mt8127 austin tree. The
> repartition tool has been tested against synthetic Fire 7 GPTs and the
> installer against a synthetic TWRP environment, the kernel fragment symbols
> were checked against this kernel's Kconfig files, and the blob list was
> checksum-verified against the Fire OS dump; nothing beyond that has run on
> hardware. Expect a bring-up: the items marked *needs checking on a device*
> below are the ones most likely to need work.

## What is different from ford

Both tablets are MT8127 boards and share the same kernel tree
(`kernel/amazon/mt8127-common`), the same common device tree
(`device/amazon/mt8127-common`), the same TWRP, and (apart from audio and the
camera) the same blobs. Nothing in the common kernel tree or common device tree
needs to change: this kernel builds its board directory
(`arch/arm/mach-mt8127/ford/`) for both boards and already contains the austin
variants, selected with `CONFIG_AUSTIN_PROJECT`. The port is:

| Item | ford (2015) | austin (2017) |
| --- | --- | --- |
| Kernel defconfig | `ford_defconfig` | `austin_defconfig` |
| Panel | 600x1024 portrait (LVDS bridge, rotation 270) | 600x1024 landscape (DSI, rotation 0) |
| Touch | FocalTech FT5436i / GSLX680 / SSD60xx | Goodix GT9xx |
| Cameras | gc2355 / gc0312 / hi704 | sp2509 (main), gc2355, sp0a19, gc0312 (front) |
| Charger / gauge | BQ24296 | BQ24296 + SN2871, battery lifetime data, two battery profiles |
| Sensors | accelerometer, ALS/PS, gyro, compass | same, plus hall sensor |
| Audio | smartvolume CSVs only | smartvolume CSVs + `audio-algorithms/*.cfg` (AFE, EQ, MBCL, filter bank), needs `libasp`/`libcjson` |
| `ro.sf.hwrotation` | 270 | 0 |
| Vendor blobs | `vendor/amazon/ford` | `vendor/amazon/austin` (in this repository, see below) |

The kernel side of that table is already handled by the austin hardware files
that ship in the shared kernel tree (touch, LCM list, DCT/GPIO, fuel gauge
tables); this device tree only has to select them and add the Android 11 pieces
that Amazon's GPL drop predates (see below).

## Status

Known to work (from the austin hardware the kernel supports):

- Display (600x1024 landscape), GPU (Mali-450, OpenGL ES 2.0), hardware video decoding
- Goodix touchscreen, volume keys, hall sensor, battery/charging with the austin fuel gauge
- Wi-Fi and Bluetooth (MT6620 combo, same as ford)
- Cameras through the MTK HAL (sensor set above)

Needs checking on a device:

- **Everything, really** — no build of this tree has been run. First bring-up
  items: does it boot, is the touchscreen orientation/axis mapping right, are
  the DSI panels (nt51021_inx, ota7290b_auo/hsd) detected, does audio route
  correctly with the austin `audio-algorithms` coefficients.
- Headphone jack and the (untested on ford) USB OTG.
- The battery gauge: austin has a different fuel gauge (SN2871 + two battery
  profiles) than ford.
- The partition sizes `austin_repart` uses (`repartition/austin_repart.c`, the
  defines at the top). They are the values an austin's Fire OS image was built
  with; confirm them with `austin_repart status` before flashing a repartition
  zip, and adjust the defines if the hardware disagrees.

Known issues inherited from the ford bring-up:

- SELinux is permissive.
- Video is encoded in software.
- WPA3 (SAE) is off: the MT6620 fails SAE handshakes.
- The system WebView is pinned to Chromium 145 (last version that runs on an
  OpenGL ES 2.0 GPU). Don't switch WebView to a newer one.
- The camera provider can crash in rare cases; the camera recovers by itself.

## The Android 11 kernel config fragment

`austin_defconfig` in the kernel tree is Amazon's GPL drop. Against
`ford_defconfig` — the config the working ford port boots — it is missing
exactly the Android 11 pieces: `CONFIG_NAMESPACES` and the UTS/IPC/user/net
namespace symbols, `CONFIG_SDCARD_FS`, `CONFIG_SECURITY_PERF_EVENTS_RESTRICT`
and the binder device list, and it predates ART's `memfd_create` use.
Rewriting the defconfig in the shared kernel repo would affect the ford builds
too, so the delta lives here instead:

- `android-18.1.config` — the fragment: `CONFIG_AUSTIN_PROJECT`, the namespace
  set, `CONFIG_SECCOMP` (the filter symbol is select-only on arm),
  `CONFIG_SDCARD_FS` (this kernel has no overlayfs at all, so sdcardfs is the
  only emulated-storage option for Android 11), the binder device list and
  `CONFIG_SECURITY_PERF_EVENTS_RESTRICT`.

Two things worth knowing, both checked against the kernel sources:

- `CONFIG_ANDROID_BINDER_DEVICES="binder,hwbinder,vndbinder"` is the 3.10
  binder's device list, not binderfs. This kernel's binder creates the three
  nodes for Android 11's `init.rc` to symlink; there is no binderfs in it.
- There is no `CONFIG_MEMFD_CREATE` in 3.10. This kernel backports
  `memfd_create()` from 3.17 into `mm/shmem.c` unconditionally, so the ART JIT
  works without a config symbol.
- `BoardConfig.mk` sets `TARGET_KERNEL_ADDITIONAL_CONFIG := android-18.1.config`
  and `BOARD_KERNEL_CONFIG_SRC := arch/arm/configs/austin_L18.config.bugfix`.
- `kernelextras.mk` (included from `device.mk`) copies the fragment into the
  kernel tree as `arch/arm/configs/austin_L18.config.bugfix` when the tree is
  inside the build. If `kernel/amazon/mt8127-common` is a symlink to a checkout
  elsewhere, copy it by hand:
  `cp device/amazon/austin/android-18.1.config <kernel>/arch/arm/configs/austin_L18.config.bugfix`

The `.bugfix` name only has to differ from `austin_defconfig`, which is the
base config `kernel.mk` reads first; the fragment is merged on top of it with
`merge_config.sh -m` and an `alldefconfig` pass, and `kernel.mk` leaves the
file in place for the next build. The defconfig itself stays untouched, so the
kernel tree is still shared with ford's builds.

After a build, `out/target/product/austin/obj/KERNEL_OBJ/.config` should end up
with `CONFIG_AUSTIN_PROJECT=y`, `CONFIG_ANDROID_BINDER_DEVICES=...`,
`CONFIG_NAMESPACES=y` and `CONFIG_SDCARD_FS=y`; if it doesn't, the fragment
never reached the kernel tree (see the symlink case above).

## Installing

You need the unlocked bootloader and TWRP for austin (the `amonet` unlock; TWRP
patches the boot image on every flash).

**Never write `boot.img` with dd or fastboot.** Always flash zips in TWRP:
TWRP adds the header the unlocked bootloader needs.

LineageOS 18.1 needs a `/vendor` partition, which austin doesn't have from the
factory: Fire OS keeps the whole system image in the `system` partition, and
that partition is too small for an Android 11 system image anyway (1200 MiB on
the units seen so far).

`repartition/` in this repository has austin's version of ford's repartition
tool. It turns the stock table

```
system 1200 MiB | cache 250 MiB | userdata ...
```

into

```
system 2048 MiB | vendor 256 MiB | cache 128 MiB | userdata ...
```

and back, by rewriting only the GPT: p1-p10 (preloader data, LK, boot, recovery,
TEE1/TEE2, the keybox and the log partition) keep their offsets, so the
amonet-patched boot chain and TWRP survive, and userdata keeps its start
address whenever the new layout leaves it enough room, so no other partition
moves. `austin_repart status` prints the real table; the tool refuses any disk
whose p1-p10 are not the known Fire 7 table, refuses to leave userdata below
1 GiB, and verifies the new table (including the backup copy) before it exits.

The stock/treble decision looks at the **names** and the **shape** of p11-p14
(a contiguous `system`/`cache`/`userdata` with `userdata` running to the last
usable sector is the stock layout), not at the exact factory sizes. A unit whose
factory split is not 1200/250 is recognised, converted and — after the reboot
that flashing forces — converted back to its own numbers, which the tool saves
next to the GPT backup as `austin_stock_split` in the `--backup` directory.

### Building the flashable zips

```bash
source build/envsetup.sh
lunch lineage_austin-userdebug
m austin_repart
device/amazon/austin/repartition/mkzips.sh
```

That writes `austin-repartition-treble-<date>.zip` and
`austin-repartition-stock-<date>.zip` into `out/target/product/austin/`.
`mkzips.sh` refuses a binary that `file` does not call a statically linked ARM
executable, because TWRP has no dynamic loader set up for a custom binary.

### Running the tool on the device

The zips above are the normal path — you do not need to handle the binary
yourself unless you want to inspect the table or drive it by hand. In that case
it still has to be a **static ARM** executable: TWRP on austin has no dynamic
loader set up for a custom binary, so a dynamically linked one fails with
"no such file or directory" even though the file is there and executable.

**A ready-built one is checked in** at `repartition/prebuilt/austin_repart` — a
50 KB static ELF32 ARM binary (Cortex-A7, EABI5 hard-float, no `PT_INTERP`), built
from `repartition/austin_repart.c` by `repartition/prebuilt/build.sh`. To use it:

```bash
adb push repartition/prebuilt/austin_repart /sbin/austin_repart
adb shell chmod 755 /sbin/austin_repart
adb shell /sbin/austin_repart status
```

Rebuild it after changing the source, and rebuild it *before trusting* it if the
source has moved on — nothing forces the checked-in copy to match:

```bash
./repartition/prebuilt/build.sh                      # zig, fetched into a venv
CC=arm-linux-gnueabihf-gcc ./repartition/prebuilt/build.sh
```

`build.sh` refuses to leave a dynamically linked or non-ARM binary behind, so a
mistake fails at build time rather than on the device. `mkzips.sh` falls back to
this prebuilt if `austin_repart` has not been built into `out/` yet.

The simplest route without a full LineageOS checkout:

```bash
# from this directory
arm-linux-gnueabihf-gcc -O2 -static -D_FILE_OFFSET_BITS=64 \
    -o austin_repart_arm repartition/austin_repart.c
```

Any static ARM cross compiler works — Debian/Ubuntu's
`gcc-arm-linux-gnueabihf`, the NDK's
`armv7a-linux-androideabi21-clang -static`, or Zig, which needs no install:

```bash
python3 -m venv /tmp/zig
/tmp/zig/bin/pip install ziglang
/tmp/zig/bin/python-zig cc -target arm-linux-musleabihf -mcpu=arm1176jzf_s \
    -Os -static -D_FILE_OFFSET_BITS=64 \
    -o austin_repart_arm repartition/austin_repart.c
```

Note the command is `python-zig`, not `zig` — the wheel installs a wrapper
under that name. `arm-linux-musleabihf` is the target that matters: the
`androeabi` and `gnueabihf` targets either have no libc for Zig or require
dynamic linking, and both fail on a tool that has to be static.

Then confirm it really is static before copying it across, because this is the
failure that wastes an afternoon:

```bash
readelf -l austin_repart_arm | grep -c INTERP    # must print 0
```

`mkzips.sh` does the same check with `file` and refuses anything else.

Push it and run it from TWRP's shell (TWRP's `adb` works while recovery is
running), or copy it to the microSD card and run it from there:

```bash
adb push austin_repart_arm /sbin/austin_repart
adb shell chmod 755 /sbin/austin_repart
adb shell /sbin/austin_repart status               # read-only, safe
adb shell /sbin/austin_repart --dry-run treble     # prints the new table only
```

Points worth knowing:

- The device node is `/dev/block/mmcblk0` on austin; `--device` defaults to it,
  so no argument is needed on the device (pass `--device` only when working on
  an image file).
- `--backup DIR` writes the old GPT *and* the factory split there. Put it on the
  microSD card, not `/tmp`: recovery reboots wipe `/tmp`, and that is exactly
  the file `stock` needs afterwards to restore the device's own sizes.
- `/sbin` lives in the ramdisk and disappears on reboot, which is what you want
  for a one-off inspection.

### Flashing

1. Boot TWRP (the austin `amonet` unlock; TWRP re-applies the exploit header on
   every flash).
2. Flash `austin-repartition-treble-<date>.zip`. It shows the table it found,
   the table it will write, and asks nothing; it saves the old GPT to the
   microSD card (or `/tmp`) first. If it says the kernel still uses the old
   table, reboot to recovery and flash the same zip again.
3. Reboot to recovery once more so TWRP sees the new layout.
4. Flash the LineageOS zip and, optionally, Android 11 ARM GApps.
5. Wipe Dalvik/cache, reboot.

To go back to Fire OS, flash `austin-repartition-stock-<date>.zip` and then a
stock image. **Switching layouts erases system, cache, data and internal
storage**; a microSD card is not touched.

If TWRP has no `mke2fs`/`make_ext4fs` compiled in, the repartition zip says so
and leaves formatting to TWRP's Wipe menu: format `system`, `vendor`, `cache`
and `data` (ext4) there before flashing the ROM.

## Repositories

| Path | Repository | Branch |
| --- | --- | --- |
| device/amazon/austin | m4xpxx/device_amazon_ford (this repo) | lineage-18.1 |
| device/amazon/mt8127-common | Yanny57/device_amazon_mt8127-common | lineage-18.1 |
| kernel/amazon/mt8127-common | Yanny57/kernel_amazon_mt8127-common | lineage-18.1 |
| vendor/amazon/mt8127-common | Yanny57/vendor_amazon_mt8127-common | lineage-18.1 |

`device/amazon/mt8127-common` and the kernel are shared with ford and are used
unmodified; austin support in them is already upstream.

The austin-only blobs are in **this** repository, under
`device/amazon/austin/proprietary/`, and `austin-vendor.mk` installs them.
There is no `vendor/amazon/austin` repository: the 22 files austin needs on top
of the shared MT8127 vendor tree are 6.4 MB, and repo cannot check out a second
project inside `device/amazon/austin/` anyway, so the separate vendor repo the
ford port uses has no equivalent here. `proprietary-files.txt` lists them with
their Fire OS paths, `extract-files.sh` refreshes them from a device or a dump,
and `setup-makefiles.sh` checks that the three (`proprietary-files.txt`,
`proprietary/`, `austin-vendor.mk`) still agree.

`thermal.policy.conf` is the one file where austin and ford disagree at the same
destination (`/vendor/odm/etc/`): austin's trips 5-10 °C earlier, uses the
cpuhotplug cooling device and throttles the charger. `PRODUCT_COPY_FILES` keeps
the first entry per destination, so `device.mk` inherits `austin-vendor.mk`
*before* `mt8127-common.mk`.

Changes to LineageOS itself (frameworks/av, hardware/interfaces,
packages/apps/AudioFX, packages/modules/NetworkStack, system/bt,
system/libhidl) are patches in `device/amazon/mt8127-common/patches` and are
shared with ford.

## Building

```bash
repo init -u https://github.com/LineageOS/android.git -b lineage-18.1
mkdir -p .repo/local_manifests
curl -o .repo/local_manifests/austin.xml \
    https://raw.githubusercontent.com/m4xpxx/device_amazon_ford/lineage-18.1/local_manifests/austin.xml
repo sync -c -j8
bash device/amazon/mt8127-common/patches/patch.sh
source build/envsetup.sh
lunch lineage_austin-userdebug
mka bacon
```

The kernel is built with GCC 4.8 (arm-eabi-4.8, in the local manifest): GCC 4.9
kernels reset a few seconds into boot. Set `LC_ALL=C` for the build.

On hosts whose `/etc/mke2fs.conf` enables newer ext4 features (such as
`orphan_file`), the tree's mke2fs fails while building APEXes. Point
`MKE2FS_CONFIG` at a config without them and export `ALLOW_NINJA_ENV=true`, so
Soong passes it through.

## Credits

- ggow and the cm14-mt8127 team for the austin and ford device, kernel and
  vendor trees
- Yanny57 for the LineageOS 18.1 ford work this tree is ported from
- The LineageOS team
- Everyone behind the amonet bootloader unlock and TWRP for austin
