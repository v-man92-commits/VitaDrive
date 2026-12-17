#!/bin/sh
# Builds VitaDrive (USB drive module, built-in driver helper, bridges, app)
# into build/VitaDrive.vpk.
# Needs VitaSDK: VITASDK set and $VITASDK/bin on PATH.
set -e
: "${VITASDK:?set VITASDK to your VitaSDK folder}"
export PATH="$VITASDK/bin:$PATH"
cd "$(dirname "$0")"
B=build
rm -rf "$B" && mkdir -p "$B/stubs"
CFLAGS="-O2 -Wall -Wextra -std=gnu17"
BUILD_ID="${BUILD_ID:-$(TZ=Australia/Sydney date +%d%b-%H%M)}"   # shown on screen and in the log

echo "== kernel helper"
arm-vita-eabi-gcc $CFLAGS -nostdlib -Wl,-q kernel/vitadrive_kern.c \
    -lSceSysclibForDriver_stub -lSceSysmemForDriver_stub -lSceIofilemgrForDriver_stub \
    -lSceUdcdForDriver_stub -ltaihenForKernel_stub -o "$B/vitadrive_kern.elf"
vita-elf-create -e kernel/exports.yml "$B/vitadrive_kern.elf" "$B/vitadrive_kern.velf"
vita-make-fself -c "$B/vitadrive_kern.velf" "$B/vitadrive_kern.skprx"

echo "== user stubs for the helper's syscalls"
vita-elf-export k "$B/vitadrive_kern.elf" kernel/exports.yml "$B/stubs/VitaDriveKernel.yml"
vita-libs-gen "$B/stubs/VitaDriveKernel.yml" "$B/stubs"
make -s -C "$B/stubs" ARCH="$VITASDK/bin/arm-vita-eabi" >/dev/null

echo "== user bridge module"
arm-vita-eabi-gcc $CFLAGS -nostdlib -Wl,-q user/vitadrive_user.c -L"$B/stubs" -lVitaDriveKernel_stub -o "$B/vitadrive_user.elf"
vita-elf-create -e user/exports.yml "$B/vitadrive_user.elf" "$B/vitadrive_user.velf"
vita-make-fself -c "$B/vitadrive_user.velf" "$B/vitadrive_user.suprx"
mkdir -p "$B/ustubs"
vita-elf-export u "$B/vitadrive_user.elf" user/exports.yml "$B/ustubs/VitaDriveUser.yml"
vita-libs-gen "$B/ustubs/VitaDriveUser.yml" "$B/ustubs"
# The app finds the bridge's functions by NID at run time (see app/main.c)
python3 - "$B/ustubs/VitaDriveUser.yml" > "$B/vd_nids.h" <<'PY'
import re, sys
t = open(sys.argv[1]).read()
lib = re.search(r'VitaDriveUser:\s*\n\s*nid: (0x[0-9a-fA-F]+)\s*\n\s*kernel', t).group(1)
print('#define VD_USER_LIB_NID ' + lib)
for name, nid in re.findall(r'(vd\w+): (0x[0-9a-fA-F]+)', t):
    print('#define NID_%s %s' % (name, nid))
PY

echo "== USB drive module (stage 2)"
T=third_party
MSC_INC="-Imsc/shim -Imsc -I$T/tinyusb/src -I$T/dspicodrive"
KFLAGS="-O2 -Wall -nostdlib -ffreestanding"
mkdir -p "$B/msc"
for f in msc/vd_usbd.c msc/vd_platform.c msc/vd_log.c msc/vd_files.c msc/vd_msc_cb.c $T/tinyusb/src/class/msc/msc_device.c; do
    arm-vita-eabi-gcc $KFLAGS -std=gnu17 $MSC_INC -c "$f" -o "$B/msc/$(basename "$f").o"
done
for f in msc/vd_msc_main.cpp msc/vd_mount.cpp $T/dspicodrive/ImageDisk.cpp $T/dspicodrive/OpticalDrive.cpp; do
    arm-vita-eabi-g++ $KFLAGS -std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit \
        $MSC_INC '-DIMAGEDISK_READ_KEYXY()=0xFFFF' -c "$f" -o "$B/msc/$(basename "$f").o"
done
arm-vita-eabi-g++ $KFLAGS -Wl,-q "$B"/msc/*.o -lSceSysclibForDriver_stub -lSceSysmemForDriver_stub \
    -lSceThreadmgrForDriver_stub -lSceIofilemgrForDriver_stub -lSceUdcdForDriver_stub -lSceCpuForDriver_stub \
    -lgcc -o "$B/vitadrive_msc.elf"
vita-elf-create -e msc/exports.yml "$B/vitadrive_msc.elf" "$B/vitadrive_msc.velf"
vita-make-fself -c "$B/vitadrive_msc.velf" "$B/vitadrive_msc.skprx"
mkdir -p "$B/mstubs" "$B/mustubs"
vita-elf-export k "$B/vitadrive_msc.elf" msc/exports.yml "$B/mstubs/VitaDriveMsc.yml"
vita-libs-gen "$B/mstubs/VitaDriveMsc.yml" "$B/mstubs"
make -s -C "$B/mstubs" ARCH="$VITASDK/bin/arm-vita-eabi" >/dev/null

echo "== USB drive bridge"
arm-vita-eabi-gcc $CFLAGS -nostdlib -Wl,-q $MSC_INC user/vitadrive_mscuser.c -L"$B/mstubs" -lVitaDriveMsc_stub -o "$B/vitadrive_mscuser.elf"
vita-elf-create -e user/mscuser_exports.yml "$B/vitadrive_mscuser.elf" "$B/vitadrive_mscuser.velf"
vita-make-fself -c "$B/vitadrive_mscuser.velf" "$B/vitadrive_mscuser.suprx"
vita-elf-export u "$B/vitadrive_mscuser.elf" user/mscuser_exports.yml "$B/mustubs/VitaDriveMscUser.yml"
python3 - "$B/mustubs/VitaDriveMscUser.yml" > "$B/vd_nids2.h" <<'PY'
import re, sys
t = open(sys.argv[1]).read()
lib = re.search(r'VitaDriveMscUser:\s*\n\s*nid: (0x[0-9a-fA-F]+)\s*\n\s*kernel', t).group(1)
print('#define VD_MSCUSER_LIB_NID ' + lib)
for name, nid in re.findall(r'(vdm\w+): (0x[0-9a-fA-F]+)', t):
    print('#define NID_%s %s' % (name, nid))
PY

echo "== app"
WEB=$T/dspicodrive/web
WEB_INC="-Iapp/shim -Iapp -I$WEB $MSC_INC"
APP_OBJS=""
for f in app/cue_glue.cpp app/cue_cdtext.cpp $T/dspicodrive/CueSheet.cpp \
         app/web_bridge.cpp $WEB/webServer.cpp $WEB/webApp.cpp $WEB/webPage.cpp; do
    o="$B/app_$(basename "${f%.cpp}").o"
    arm-vita-eabi-g++ -O2 -Wall -std=gnu++17 -ffreestanding -fno-exceptions -fno-rtti -fno-threadsafe-statics \
        -fno-use-cxa-atexit '-DWEBAPP_HW_ENTROPY()=vd_entropy()' -DWEBAPP_PORT=vd_webPort -include app/vd_webcfg.h \
        $WEB_INC -c "$f" -o "$o"
    APP_OBJS="$APP_OBJS $o"
done
for f in $WEB/httputil.c app/vd_net.c; do
    o="$B/app_$(basename "${f%.c}").o"
    arm-vita-eabi-gcc $CFLAGS -ffreestanding $WEB_INC -c "$f" -o "$o"
    APP_OBJS="$APP_OBJS $o"
done
arm-vita-eabi-gcc $CFLAGS -ffreestanding -nostdlib -Wl,-q -Wl,-e,_start -DBUILD_ID="\"$BUILD_ID\"" \
    -I"$B" -I$WEB $MSC_INC app/main.c app/imageinfo.c app/font.c app/minilibc.c $APP_OBJS \
    -ltaihen_stub -lSceLibKernel_stub -lSceDisplay_stub -lSceCtrl_stub \
    -lSceSysmem_stub -lSceIofilemgr_stub -lSceAppMgr_stub -lSceUsbstorVStorDriver_stub \
    -lSceMtpIfDriver_stub -lSceShellSvc_stub -lSceProcessmgr_stub -lSceKernelThreadMgr_stub \
    -lSceNet_stub -lSceNetCtl_stub -lSceSysmodule_stub -lgcc -o "$B/vitadrive.elf"
vita-elf-create "$B/vitadrive.elf" "$B/vitadrive.velf"
vita-make-fself -c "$B/vitadrive.velf" "$B/eboot.bin"   # unsafe: it loads a kernel module
vita-mksfoex -s TITLE_ID=VITADRIVE -s APP_VER=00.10 -d ATTRIBUTE2=12 "VitaDrive" "$B/param.sfo"
vita-pack-vpk -s "$B/param.sfo" -b "$B/eboot.bin" \
    -a "$B/vitadrive_kern.skprx=module/vitadrive_kern.skprx" \
    -a "$B/vitadrive_user.suprx=module/vitadrive_user.suprx" \
    -a "$B/vitadrive_msc.skprx=module/vitadrive_msc.skprx" \
    -a "$B/vitadrive_mscuser.suprx=module/vitadrive_mscuser.suprx" \
    -a sce_sys/icon0.png=sce_sys/icon0.png \
    "$B/VitaDrive.vpk"
python3 tools/check_segments.py "$B"/*.elf || { echo "segment alignment check failed"; exit 1; }
echo "== done: $B/VitaDrive.vpk"
