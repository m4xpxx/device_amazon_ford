# LineageOS 18.1 for the Amazon Fire 7 (2017, "austin") — PORT, UNTESTED

Unofficial LineageOS 18.1 (Android 11) for the **7th generation Fire 7**
(MediaTek MT8127, Mali-450 MP4, 1 GB RAM, kernel 3.10, 600x1024 panel), ported
from the [device_amazon_ford](https://github.com/Yanny57/device_amazon_ford)
tree for the 5th generation Fire 7 (2015). This is a fork of that tree with the
board-specific pieces switched to austin.

> **Untested port.** Nothing in this tree has booted on an austin yet: it was
> written against the austin GPL kernel source, the austin TWRP device tree, the
> austin Fire OS 5.1.1 system dump and the cm14-mt8127 austin tree, and its
> makefiles were checked with a stub build system only. Expect a bring-up: the
> items marked *needs checking on a device* below are the ones most likely to
> need work.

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
| Vendor blobs | `vendor/amazon/ford` | `vendor/amazon/austin` |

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
- The charging thresholds in the repartition tool (see below).

Known issues inherited from the ford bring-up:

- SELinux is permissive.
- Video is encoded in software.
- WPA3 (SAE) is off: the MT6620 fails SAE handshakes.
- The system WebView is pinned to Chromium 145 (last version that runs on an
  OpenGL ES 2.0 GPU). Don't switch WebView to a newer one.
- The camera provider can crash in rare cases; the camera recovers by itself.

## The Android 11 kernel config fragment

`austin_defconfig` in the kernel tree is Amazon's GPL drop. It is not
Android 11-ready: it has no binderfs devices, no `CONFIG_NAMESPACES`, no
`CONFIG_SECCOMP_FILTER`, `CONFIG_SDCARD_FS`, and it predates ART's
`memfd_create` use. Rewriting it in the shared kernel repo would affect nothing
but this device, so the delta lives here instead:

- `android-18.1.config` — the fragment (`CONFIG_AUSTIN_PROJECT`,
  binderfs devices, namespaces, seccomp filter, `CONFIG_MEMFD_CREATE`,
  `CONFIG_SDCARD_FS` off).
- `BoardConfig.mk` sets `TARGET_KERNEL_ADDITIONAL_CONFIG := android-18.1.config`
  and `BOARD_KERNEL_CONFIG_SRC := arch/arm/configs/austin_L18.config.bugfix`.
- `kernelextras.mk` (included from `device.mk`) copies the fragment into the
  kernel tree as `arch/arm/configs/austin_L18.config.bugfix` when the tree is
  inside the build. If `kernel/amazon/mt8127-common` is a symlink to a checkout
  elsewhere, copy it by hand:
  `cp device/amazon/austin/android-18.1.config <kernel>/arch/arm/configs/austin_L18.config.bugfix`

The `.bugfix` suffix is not cosmetic: `build/tasks/kernel.mk` deletes the
merged file after reading it (`apply_kernel_additional_config`), so a file
named without it would be gone after the first build and the next build would
fail. Merging happens after the defconfig, so the defconfig stays untouched and
shares the kernel tree with ford's builds.

After a build, `out/target/product/austin/obj/KERNEL_OBJ/.config` should end up
with `CONFIG_AUSTIN_PROJECT=y`, `CONFIG_ANDROID_BINDER_DEVICES=...` and
`CONFIG_NAMESPACES=y`; if it doesn't, the fragment never reached the kernel
tree (see the symlink case above).

## Installing

You need the unlocked bootloader and TWRP for austin (the `amonet` unlock; TWRP
patches the boot image on every flash).

**Never write `boot.img` with dd or fastboot.** Always flash zips in TWRP:
TWRP adds the header the unlocked bootloader needs.

LineageOS 18.1 needs a `/vendor` partition, which austin doesn't have from the
factory: Fire OS keeps the whole system image in the 1200 MiB `system`
partition.

The blocker is the repartition tool: `mt8127-common/repartition/ford_repart`
hard-codes ford's p1-p10 table and its system/cache sizes and refuses any other
disk, and the zip's device guard only accepts `ford`. An austin zip needs
austin's real table and sizes first (read them with `sgdisk --print` on an
austin, or with the `vpartition` helper in the Fire OS dump). Until then this
tree makes the same partition assumption as ford, so on a stock austin the
build has no `vendor` partition to flash into.

The rest of the install is the same as ford: flash the repartition zip, reboot
to recovery, flash the LineageOS zip and (optionally) Android 11 ARM GApps,
wipe Dalvik/cache, reboot. As for ford, **switching layouts erases system,
cache, data and internal storage**.

## Repositories

| Path | Repository | Branch |
| --- | --- | --- |
| device/amazon/austin | m4xpxx/device_amazon_austin | lineage-18.1 |
| device/amazon/mt8127-common | Yanny57/device_amazon_mt8127-common | lineage-18.1 |
| kernel/amazon/mt8127-common | Yanny57/kernel_amazon_mt8127-common | lineage-18.1 |
| vendor/amazon/mt8127-common | Yanny57/vendor_amazon_mt8127-common | lineage-18.1 |
| vendor/amazon/austin | m4xpxx/vendor_amazon_austin | lineage-18.1 |

`device/amazon/mt8127-common` and the kernel are shared with ford and are used
unmodified; austin support in them is already upstream. `vendor/amazon/austin`
is created by this port from the cm14-mt8127 austin vendor tree plus the austin
Fire OS dump; its `proprietary-files.txt` mirrors what is in `vendor/amazon/ford`
plus `libasp.so`, `libcjson.so` and `vendor/etc/audio-algorithms/`.

Changes to LineageOS itself (frameworks/av, hardware/interfaces,
packages/apps/AudioFX, packages/modules/NetworkStack, system/bt,
system/libhidl) are patches in `device/amazon/mt8127-common/patches` and are
shared with ford.

## Building

```bash
repo init -u https://github.com/LineageOS/android.git -b lineage-18.1
mkdir -p .repo/local_manifests
curl -o .repo/local_manifests/austin.xml \
    https://raw.githubusercontent.com/m4xpxx/device_amazon_austin/lineage-18.1/local_manifests/austin.xml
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
