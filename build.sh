#!/bin/sh
# Builds VitaDrive (kernel helper + app) into build/VitaDrive.vpk.
# Needs VitaSDK: VITASDK set and $VITASDK/bin on PATH.
set -e
: "${VITASDK:?set VITASDK to your VitaSDK folder}"
export PATH="$VITASDK/bin:$PATH"
cd "$(dirname "$0")"
B=build
rm -rf "$B" && mkdir -p "$B/stubs"
CFLAGS="-O2 -Wall -Wextra -std=gnu17"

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

echo "== app"
arm-vita-eabi-gcc $CFLAGS -ffreestanding -nostdlib -Wl,-q -Wl,-e,_start \
    app/main.c app/imageinfo.c app/font.c -L"$B/stubs" \
    -lVitaDriveKernel_stub -ltaihen_stub -lSceLibKernel_stub -lSceDisplay_stub -lSceCtrl_stub \
    -lSceSysmem_stub -lSceIofilemgr_stub -lSceAppMgr_stub -lSceUsbstorVStorDriver_stub \
    -lSceMtpIfDriver_stub -lSceProcessmgr_stub -lSceKernelThreadMgr_stub -lgcc -o "$B/vitadrive.elf"
vita-elf-create "$B/vitadrive.elf" "$B/vitadrive.velf"
vita-make-fself -c "$B/vitadrive.velf" "$B/eboot.bin"   # unsafe: it loads a kernel module
vita-mksfoex -s TITLE_ID=VITADRIVE -d ATTRIBUTE2=12 "VitaDrive" "$B/param.sfo"
vita-pack-vpk -s "$B/param.sfo" -b "$B/eboot.bin" \
    -a "$B/vitadrive_kern.skprx=module/vitadrive_kern.skprx" \
    -a sce_sys/icon0.png=sce_sys/icon0.png \
    "$B/VitaDrive.vpk"
echo "== done: $B/VitaDrive.vpk"
