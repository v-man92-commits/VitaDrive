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
    $T/dspicodrive/ImageDisk.cpp $T/dspicodrive/OpticalDrive.cpp $T/dspicodrive/CueSheet.cpp app/cue_cdtext.cpp \
    /tmp/vd_msc_device.o /tmp/vd_files.o -o /tmp/vd_msc_stack_test
/tmp/vd_msc_stack_test

# The web UI: DSPicoDrive's web code with VitaDrive's bridge, on host sockets
WEB=$T/dspicodrive/web
(cd tests/web && cc -std=gnu17 -Wall -fsanitize=address,undefined -g -c ../../$WEB/httputil.c -o /tmp/vd_httputil.o && g++ -std=gnu++20 -Wall -fsanitize=address,undefined -g -DWEBAPP_PORT=18091 '-DWEBAPP_HW_ENTROPY()=((u32)getpid())' \
    -Istub -Ipsp2stub -I../../app -I../../$WEB web_harness.cpp ../../app/web_bridge.cpp \
    ../../$WEB/webApp.cpp ../../$WEB/webServer.cpp ../../$WEB/webPage.cpp /tmp/vd_httputil.o -o /tmp/vd_web_harness \
    && cp /tmp/vd_web_harness web_harness && python3 web_test.py; r=$?; rm -f web_harness pin.txt stop busy eject; exit $r)

# The kernel log: main log + ring of recent USB events
gcc -std=gnu11 -Wall -fsanitize=address,undefined -g -DVD_HOST_TEST tests/log_test.c msc/vd_log.c -o /tmp/vd_log_test && /tmp/vd_log_test
