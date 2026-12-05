# Kernel
TARGET_KERNEL_CONFIG := austin_defconfig
# austin_defconfig is Amazon's GPL drop for this tablet and was never brought up
# for Android 11. This fragment adds what Bionic, ART, netd, vold and SELinux
# need (binder devices, namespaces, seccomp, sdcardfs for emulated storage) and
# selects CONFIG_AUSTIN_PROJECT, the austin hardware support in this kernel's
# shared ford/ board directory.
# device.mk writes it into the kernel tree as
# arch/arm/configs/austin_L18.config.bugfix, which build/tasks/kernel.mk
# merges on top of austin_defconfig. The name must differ from austin_defconfig
# so the two are never confused; kernel.mk keeps the file (it does not delete
# it), so a second build reuses it.
TARGET_KERNEL_ADDITIONAL_CONFIG := android-18.1.config
BOARD_KERNEL_CONFIG_SRC := arch/arm/configs/austin_L18.config.bugfix
BOARD_KERNEL_CMDLINE := androidboot.selinux=permissive

# inherit from common mt8127
-include device/amazon/mt8127-common/BoardConfigCommon.mk

# inherit from the proprietary version
# (the austin-only blobs are in device/amazon/austin/proprietary and need no
# board config; see austin-vendor.mk)
-include vendor/amazon/mt8127-common/BoardConfigVendor.mk

# Device properties go to /vendor/build.prop (a GSI replaces /system/build.prop)
TARGET_VENDOR_PROP := device/amazon/austin/vendor.prop

# Assert
TARGET_OTA_ASSERT_DEVICE := austin

TARGET_BOOTLOADER_BOARD_NAME := austin

# TWRP
DEVICE_RESOLUTION := 600x1024

# Bug-fix builds made on the same day as an earlier one get a number after the
# date: AUSTIN_BUILD_REV=1 -> lineage-18.1-20261113-1-UNOFFICIAL-austin.zip (also
# in ro.lineage.version). Board config is read after product config, so this
# wins over vendor/lineage's LINEAGE_VERSION.
ifneq ($(AUSTIN_BUILD_REV),)
LINEAGE_VERSION := $(shell echo '$(LINEAGE_VERSION)' | sed -E 's/^([0-9.]+-[0-9]{8})-/\1-$(AUSTIN_BUILD_REV)-/')
LINEAGE_DISPLAY_VERSION := $(LINEAGE_VERSION)
endif
