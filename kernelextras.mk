#
# Put the Android 11 kernel config extras (TARGET_KERNEL_ADDITIONAL_CONFIG) into
# the kernel tree as BOARD_KERNEL_CONFIG_SRC (a name distinct from
# austin_defconfig, which is the base config), unless the tree already has it.
#
# This device tree is usually checked out by repo next to the kernel; this also
# makes a plain `repo sync` of kernel/amazon/mt8127-common buildable without
# touching that checkout. If kernel/amazon/mt8127-common is a symlink to a tree
# somewhere else, TARGET_KERNEL_SOURCE may still point at it: the copy then uses
# the resolved path.
#
# The copy can only happen while the product makefiles are read, i.e. after
# `lunch`; a `lunch` for a different device leaves the kernel tree alone
# (TARGET_DEVICE is not austin then).

ifeq ($(TARGET_DEVICE),austin)

AUSTIN_EXTRA_CONFIG := $(TARGET_KERNEL_ADDITIONAL_CONFIG)
AUSTIN_EXTRA_SRC := device/amazon/austin/$(AUSTIN_EXTRA_CONFIG)
AUSTIN_KERNEL_DIR := $(TARGET_KERNEL_SOURCE)
AUSTIN_DEFCONFIG := $(AUSTIN_KERNEL_DIR)/arch/arm/configs/austin_defconfig
AUSTIN_KCONFIG_DST := $(AUSTIN_KERNEL_DIR)/$(BOARD_KERNEL_CONFIG_SRC)

ifneq ($(AUSTIN_EXTRA_CONFIG),)
ifeq ($(wildcard $(AUSTIN_DEFCONFIG)),)
# No kernel checkout (or TARGET_KERNEL_SOURCE is unset): nothing to do here,
# kernel.mk will build the kernel its own way (usually a prebuilt).
$(info device/amazon/austin: no bootable kernel tree at '$(AUSTIN_KERNEL_DIR)', not installing the config fragment)
else ifeq ($(wildcard $(AUSTIN_KCONFIG_DST)),)
$(shell mkdir -p $(dir $(AUSTIN_KCONFIG_DST)) && cp -f $(AUSTIN_EXTRA_SRC) $(AUSTIN_KCONFIG_DST))
ifeq ($(wildcard $(AUSTIN_KCONFIG_DST)),)
$(warning device/amazon/austin: could not write $(AUSTIN_KCONFIG_DST); copy $(AUSTIN_EXTRA_SRC) there by hand)
else
$(info device/amazon/austin: wrote $(AUSTIN_KCONFIG_DST))
endif
else
# The kernel tree is shared with ford's builds: never overwrite an existing
# fragment, so a locally edited one survives `mka`.
$(info device/amazon/austin: using existing $(AUSTIN_KCONFIG_DST))
endif
endif

endif # TARGET_DEVICE == austin
