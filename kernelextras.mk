#
# Put the Android 11 kernel config extras (TARGET_KERNEL_ADDITIONAL_CONFIG) into
# the kernel tree as BOARD_KERNEL_CONFIG_SRC (.bugfix: build/tasks/kernel.mk
# deletes the merged file after reading it), unless the tree already has it.
#
# This device tree is usually checked out by repo next to the kernel; this also
# makes a plain `repo sync` of kernel/amazon/mt8127-common buildable without
# touching that checkout. The console copy targets trees whose path is inside
# the top of this build. If kernel/amazon/mt8127-common is a symlink to a tree
# somewhere else, copy the file by hand instead:
#   cp device/amazon/austin/android-18.1.config \
#       <kernel>/arch/arm/configs/austin_L18.config.bugfix

AUSTIN_EXTRA_CONFIG := $(TARGET_KERNEL_ADDITIONAL_CONFIG)
AUSTIN_KCONFIG_DST := $(TARGET_KERNEL_SOURCE)/$(BOARD_KERNEL_CONFIG_SRC)

ifneq ($(AUSTIN_EXTRA_CONFIG),)
ifneq ($(wildcard $(TARGET_KERNEL_SOURCE)/arch/arm/configs/austin_defconfig),)
ifneq ($(wildcard $(AUSTIN_KCONFIG_DST)),)
$(info device/amazon/austin: using existing $(AUSTIN_KCONFIG_DST))
else ifneq ($(wildcard $(TARGET_KERNEL_SOURCE)/Makefile),)
$(shell mkdir -p $(dir $(AUSTIN_KCONFIG_DST)) && cp -f device/amazon/austin/$(AUSTIN_EXTRA_CONFIG) $(AUSTIN_KCONFIG_DST) 2>/dev/null)
$(info device/amazon/austin: wrote $(AUSTIN_KCONFIG_DST))
endif
endif
endif
