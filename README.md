# VitaDrive

> **Beta / test software: use at your own risk.** This is an early feasibility
> build. It loads a kernel module while it runs. Test with copies of your images.

The PS Vita port of [DSPicoDrive](https://github.com/v-man92-commits/DSPicoDrive):
mount disk images stored on the Vita (`ux0:images/`) as a USB drive on a PC or
Xbox, so the Vita behaves like a USB stick or a CD/DVD drive.

## Status: stage 1 (feasibility test)

This first build uses the Vita's own USB storage driver (`SceUsbstorVStorDriver`,
the one VitaShell's USB mode uses) to share one image file at a time:

| Button | Mounts the selected image as |
|---|---|
| ✕ | USB disk (read/write); FATX, MBR/GPT and raw images get the size fix automatically |
| □ | USB disk, size fix forced (even for FAT images) |
| △ | CD-ROM drive (ISO, with the size fix) |
| ○ | unmount |
| SELECT | save the log (it is also saved after every mount) |
| R | rescan `ux0:images/` |
| START | exit (unmounts first) |

The kernel helper (`module/vitadrive_kern.skprx`, loaded only while an image is
mounted) lifts the driver's path restriction, gives non-FAT images their real
size, and logs what the driver does with the file to
`ux0:data/VitaDrive/log.txt`. Those logs decide stage 2.

Requirements: HENkaku/h-encore/Enso with taiHEN (firmware 3.60–3.74).

## Plan

1. **Stage 1 (this build):** the built-in driver. Find out which image types it
   serves correctly (FAT, FATX, ISO), at what speed, and whether the Xbox accepts it.
2. **Stage 2:** our own USB mass-storage driver as a kernel plugin on the Vita's
   USB device API (`SceUdcd`, as used by udcd-uvc and vitastick). It would serve
   sectors itself, which allows BIN/CUE (audio and mixed-mode CDs), DVD
   emulation and exactly the behaviour DSPicoDrive has, reusing its SCSI/CD code.
3. Then the DSPicoDrive feature set: create images, web/phone control, etc.

## Building

Needs [VitaSDK](https://vitasdk.org/):

```sh
export VITASDK=/usr/local/vitasdk
./build.sh                 # -> build/VitaDrive.vpk
tests/run_tests.sh         # host tests
python3 tools/check_imports.py <vita-headers> build/vitadrive.elf build/vitadrive_kern.elf
```

The app is built without newlib (only system libraries), which keeps it small.

## Contributors

- v-man92-commits
- Claude (Anthropic): AI pair-programmer, wrote most of the code

## Credits

- TheFloW, VitaShell: the USB storage driver patch offsets and the exFAT fix
- Daniel Hepper, font8x8 (public domain)
- yifanlu & team, taiHEN; the VitaSDK team

Licence: zlib, see `LICENSE.txt`.
