#!/bin/sh
# Host tests (no Vita needed).
set -e
cd "$(dirname "$0")/.."
cc -std=gnu17 -Wall -Wextra -fsanitize=address,undefined -g tests/imageinfo_test.c app/imageinfo.c -o /tmp/vd_imageinfo_test
/tmp/vd_imageinfo_test

# The USB drive stack (TinyUSB MSC + DSPicoDrive's drive code + vd_files/vd_mount)
T=third_party
S="-Imsc/shim -Imsc -I$T/tinyusb/src -I$T/dspicodrive"
SAN="-O1 -g -fsanitize=address,undefined"
cc $SAN $S -c $T/tinyusb/src/class/msc/msc_device.c -o /tmp/vd_msc_device.o
cc $SAN -std=gnu17 $S -c msc/vd_files.c -o /tmp/vd_files.o
c++ $SAN -std=gnu++17 -Wall -Wno-unused-function $S '-DIMAGEDISK_READ_KEYXY()=0xFFFF' \
    tests/msc_stack_test.cpp tests/host_platform.cpp msc/vd_mount.cpp \
    $T/dspicodrive/ImageDisk.cpp $T/dspicodrive/OpticalDrive.cpp $T/dspicodrive/CueSheet.cpp \
    /tmp/vd_msc_device.o /tmp/vd_files.o -o /tmp/vd_msc_stack_test
/tmp/vd_msc_stack_test
