# austin-only blobs, shipped in this repository (see austin-vendor.mk). This
# has to come BEFORE mt8127-common.mk: PRODUCT_COPY_FILES dedupes by
# destination, first entry wins, and austin's thermal policy has to override
# the one mt8127-common.mk inherits from the shared vendor tree.
$(call inherit-product, device/amazon/austin/austin-vendor.mk)

$(call inherit-product, device/amazon/mt8127-common/mt8127-common.mk)

# BoardConfig.mk can't write into the kernel tree, so the extra config fragment
# is written from here (product makefiles are read before the kernel config is
# used).
include device/amazon/austin/kernelextras.mk
