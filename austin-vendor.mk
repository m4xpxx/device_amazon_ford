# Copyright (C) 2026 The LineageOS Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# The austin-only blobs. Everything else the two tablets share lives in
# vendor/amazon/mt8127-common (Yanny57/vendor_amazon_mt8127-common), which is
# also where the mt8127-common-vendor.mk include pulls the austin-gated
# libMtkOmxVenc and libdpframework from.
#
# They live in device/amazon/austin/proprietary/ instead of a separate
# vendor_amazon_austin repository: repo does not allow a second project inside
# this project's path, and the rest of the austin blobs already come from the
# shared vendor/amazon/mt8127-common tree. The files are byte-identical to the
# Fire OS 5.1.1 dump; proprietary-files.txt lists them with their dump paths so
# extract-files.sh can refresh them.
#
# austin's thermal policy is NOT ford's: the trip points are 5-10 C lower, the
# cpuhotplug cooling device is used and the charger steps down instead of
# staying at 1 A. It goes to the same /vendor/odm/etc/thermal.policy.conf that
# the mt8127-common vendor tree installs; PRODUCT_COPY_FILES keeps the first
# entry per destination, so device.mk inherits this file *before*
# mt8127-common.mk to make austin's copy win.
PRODUCT_COPY_FILES += \
    device/amazon/austin/proprietary/etc/.tp/thermal.policy.conf:$(TARGET_COPY_OUT_VENDOR)/odm/etc/thermal.policy.conf \
    device/amazon/austin/proprietary/lib/libasp.so:$(TARGET_COPY_OUT_VENDOR)/lib/libasp.so \
    device/amazon/austin/proprietary/lib/libcam.paramsmgr.so:$(TARGET_COPY_OUT_VENDOR)/lib/libcam.paramsmgr.so \
    device/amazon/austin/proprietary/lib/libcameracustom.so:$(TARGET_COPY_OUT_VENDOR)/lib/libcameracustom.so \
    device/amazon/austin/proprietary/lib/libcjson.so:$(TARGET_COPY_OUT_VENDOR)/lib/libcjson.so \
    device/amazon/austin/proprietary/vendor/etc/audio-algorithms/AFE.cfg:$(TARGET_COPY_OUT_VENDOR)/etc/audio-algorithms/AFE.cfg \
    device/amazon/austin/proprietary/vendor/etc/audio-algorithms/EQ_2048.cfg:$(TARGET_COPY_OUT_VENDOR)/etc/audio-algorithms/EQ_2048.cfg \
    device/amazon/austin/proprietary/vendor/etc/audio-algorithms/MBCL.cfg:$(TARGET_COPY_OUT_VENDOR)/etc/audio-algorithms/MBCL.cfg \
    device/amazon/austin/proprietary/vendor/etc/audio-algorithms/coefs_FilterBank.cfg:$(TARGET_COPY_OUT_VENDOR)/etc/audio-algorithms/coefs_FilterBank.cfg \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/anlg_dock_headset.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/anlg_dock_headset.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/aux_digital.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/aux_digital.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/bt_a2dp.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/bt_a2dp.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/bt_a2dp_headphones.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/bt_a2dp_headphones.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/bt_a2dp_speaker.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/bt_a2dp_speaker.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/bt_sco.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/bt_sco.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/bt_sco_carkit.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/bt_sco_carkit.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/bt_sco_headset.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/bt_sco_headset.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/default.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/default.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/dgtl_dock_headeset.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/dgtl_dock_headeset.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/speaker.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/speaker.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/wired_headphone.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/wired_headphone.csv \
    device/amazon/austin/proprietary/vendor/smartvolume/austin/wired_headset.csv:$(TARGET_COPY_OUT_VENDOR)/smartvolume/austin/wired_headset.csv
