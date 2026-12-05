$(call inherit-product, device/amazon/mt8127-common/mt8127-common.mk)

$(call inherit-product-if-exists, vendor/amazon/austin/austin-vendor.mk)

# BoardConfig.mk can't write into the kernel tree, so the extra config fragment
# is written from here (product makefiles are read before the kernel config is
# used).
include device/amazon/austin/kernelextras.mk
