# VitaDrive

> **Beta / test software: use at your own risk.** This is an early feasibility
> build. It loads a kernel module while it runs. Test with copies of your images.

The PS Vita port of [DSPicoDrive](https://github.com/v-man92-commits/DSPicoDrive):
mount disk images stored on the Vita (`ux0:images/`) as a USB drive on a PC or
Xbox, so the Vita behaves like a USB stick or a CD/DVD drive.

## Status: stage 2 test build (works on Windows: disk images, ISO, BIN/CUE)

VitaDrive now has its own USB drive driver (`module/vitadrive_msc.skprx`): the
Vita becomes a USB mass storage device, and DSPicoDrive's drive code answers
the PC/Xbox. That gives disk images (any format, no size fix), ISOs as a CD/DVD
drive, BIN/CUE discs with audio tracks and CD-Text, and proper eject.

| Button | Does |
|---|---|
| ✕ | mount with the VitaDrive driver: ISO / BIN/CUE as a CD/DVD drive, anything else as a USB disk; after the host ejects it, ✕ reinserts |
| △ | mount as a CD/DVD drive (VitaDrive driver) |
| □ | mount with the Vita's built-in driver (stage 1: FAT/FATX disks only), for comparison |
| ○ | unmount (press twice if the PC wrote and hasn't ejected) |
| START | menu: create a new image, delete the selected one, save the log, web UI on/off, exit |
| SELECT | save the log to `ux0:data/VitaDrive/log.txt` (also saved after every mount) |
| R | rescan `ux0:images/` |
| L | web UI on/off |

The highlighted image's details (format, size in sectors, how it mounts; for a
BIN/CUE its files and total size) are shown under the list. New images are
blank (format them on the PC or Xbox) and are written at the memory card's
speed, about 10 MB/s. Deleting a BIN/CUE also deletes its .bin/.cdt files,
except ones another .cue in the folder uses.

BIN/CUE: put the `.cue` and its `.bin`/`.cdt` files in `ux0:images/`; the list
shows the `.cue` only. CD-Text comes from the `.cdt` file (`CDTEXTFILE` line),
or, if there is none, from the cue's `TITLE`/`PERFORMER` lines.

### Web UI

DSPicoDrive's web page, on the Vita: when the Vita is on WiFi, the screen shows
`Web UI: http://<address>  PIN nnnn`. Open that address on a phone or PC on the
same network and enter the PIN: list the images with their details, mount
(auto / read-only / as CD/DVD), unmount, reinsert, create blank images and
delete them. The PIN changes every time VitaDrive starts. It works only while
VitaDrive is open (the Vita stops apps' WiFi when they're suspended).

Stage 1 findings (the built-in driver): FAT16/FAT32 disk images work read/write;
FATX works with VitaDrive's size fix (tested in FATXplorer); its CD-ROM mode
refuses image files; eject from the PC is unreliable.

The kernel modules are only loaded while VitaDrive runs (nothing is installed
in taiHEN's config). Requirements: HENkaku/h-encore/Enso with taiHEN (3.60–3.74).

## Plan

1. **Stage 1 (done):** the built-in driver. Find out which image types it
   serves correctly (FAT, FATX, ISO), at what speed, and whether the Xbox accepts it.
2. **Stage 2 (this build, testing):** our own USB mass-storage driver as a kernel plugin on the Vita's
   USB device API (`SceUdcd`, as used by udcd-uvc and vitastick). It would serve
   sectors itself, which allows BIN/CUE (audio and mixed-mode CDs), DVD
   emulation and exactly the behaviour DSPicoDrive has, reusing its SCSI/CD code.
3. Then the DSPicoDrive feature set: web/phone control (this build, testing),
   image details and creation on the Vita's own screen.

## Building

Needs [VitaSDK](https://vitasdk.org/):

```sh
export VITASDK=/usr/local/vitasdk
./build.sh                 # -> build/VitaDrive.vpk
tests/run_tests.sh         # host tests (incl. the whole USB drive stack with a fake host)
python3 tools/check_imports.py <vita-headers> build/vitadrive.elf build/vitadrive_kern.elf
```

The app is built without newlib (only system libraries), which keeps it small.

## Contributors

- v-man92-commits
- Claude (Anthropic): AI pair-programmer, wrote most of the code

## Credits

- TheFloW, VitaShell: the USB storage driver patch offsets and the exFAT fix
- xerpi, vita-udcd-uvc: how to drive SceUdcd with a custom USB device
- TinyUSB (hathach, MIT): the MSC class, with DSPicoDrive's patches
- Daniel Hepper, font8x8 (public domain)
- yifanlu & team, taiHEN; the VitaSDK team

Licence: zlib, see `LICENSE.txt`.
