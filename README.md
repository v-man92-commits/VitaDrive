# VitaDrive

> **Beta software: use at your own risk.** VitaDrive loads kernel modules while
> it runs. Test with copies of your images.

The PS Vita port of [DSPicoDrive](https://github.com/v-man92-commits/DSPicoDrive):
mount disk images stored on the Vita (`ux0:images/`) as a USB drive on a PC or
Xbox. The Vita behaves like a USB stick or a CD/DVD drive.

![VitaDrive main screen](docs/screen_main.png)

## What it does

- **Disk images** (`.img` and others) as a USB disk, read/write: FAT16/FAT32,
  exFAT, FATX (original Xbox), anything else the PC or Xbox can use.
- **ISOs** as a CD or DVD drive.
- **BIN/CUE** as a CD drive, including audio and mixed-mode CDs, with CD-Text
  (from a `.cdt` file, or from the cue's `TITLE`/`PERFORMER` lines).
- **Eject from the PC** like a real drive; press ✕ on the Vita to put the disc back.
- **Create blank images** (8 MB Xbox memory unit up to 64 GB) and **delete images**.
  Deleting a BIN/CUE also deletes its `.bin`/`.cdt` files, unless another `.cue` uses them.
- **Details** of the highlighted image: format, size in sectors, how it mounts. Each type has its own colour in the list.
- **Web UI**: control it from a phone or PC on the same WiFi (DSPicoDrive's page).

![Mounted](docs/screen_mounted.png)

## Requirements

- A PS Vita / PS TV with HENkaku, h-encore or Enso and taiHEN (firmware 3.60–3.74).
- Nothing to install in taiHEN's config: the modules are only loaded while VitaDrive runs.

## Use

1. Install `VitaDrive.vpk` with VitaShell.
2. Copy images to `ux0:images/` (for a BIN/CUE: the `.cue` and its `.bin`/`.cdt` files;
   the list shows only the `.cue`).
3. If VitaShell's USB mode is on, turn it off. Start VitaDrive and connect the USB cable.
4. Highlight an image and press ✕.

| Button | Does |
|---|---|
| ✕ | mount: ISO / BIN/CUE as a CD/DVD drive, anything else as a USB disk. After the PC ejects it, ✕ puts it back |
| △ | mount as a CD/DVD drive |
| ○ | unmount (press twice if the PC wrote to it and hasn't ejected it) |
| START | menu: create a new image, delete the selected one, save the log, web UI on/off, exit |
| SELECT | save the log to `ux0:data/VitaDrive/log.txt` |
| R | rescan `ux0:images/` |
| L | web UI on/off |

While an image is mounted, the PS button is locked and the Vita doesn't go to
sleep on its own. One image at a time.

### Creating images

START → *Create a new image* → pick a size (*Custom*: ←/→ 1 MB, L/R 64 MB) →
✕ → edit the name (↑/↓ letter, ←/→ move) → ✕. The image is blank: format it on
the PC or Xbox (FAT32, exFAT, FATX...). It's written at the memory card's speed,
about 10 MB/s (4 GB takes about 7 minutes); ○ cancels.

![Create](docs/screen_create.png)

### Web UI

When the Vita is on WiFi, the top of the screen shows
`Web UI: http://<address>  PIN nnnn`. Open the address on a phone or PC on the
same network and enter the PIN: mount (auto / read-only / as CD/DVD), unmount,
reinsert, details, create and delete. The PIN changes every time VitaDrive
starts. It only works while VitaDrive is open.

<img src="docs/web_ui.png" width="320" alt="Web UI">

## Tested

- Windows: FAT16/FAT32 images (read/write), FATX in FATXplorer, ISO as CD/DVD
  (including a 6 GB Windows 11 ISO),
  BIN/CUE with audio tracks and CD-Text, eject and reinsert.
- Copy speed: about 3 MB/s in TeraCopy.
- Original Xbox: not tested yet.

## How it works

`module/vitadrive_msc.skprx` makes the Vita a USB mass-storage device through
the Vita's USB device API (`SceUdcd`). Behind it runs DSPicoDrive's drive code
unchanged: TinyUSB's MSC class (with DSPicoDrive's patches) and its disk / CD /
DVD emulation (READ TOC, READ CD, audio tracks, CD-Text, DVD structures). Images
are read and written with the Vita's file I/O; a BIN/CUE's `.bin` files are
served back to back as one disc. The app finds the module's functions through a
small user bridge module (`vitadrive_mscuser.suprx`).

The first version used the Vita's built-in USB storage driver (VitaShell's USB
mode) instead. It handles FAT and FATX disks but refuses image files as a
CD-ROM, so it was replaced. That code is still in the source (build with
`-DVD_STAGE1` to get it back on □).

## Building

Needs [VitaSDK](https://vitasdk.org/):

```sh
export VITASDK=/usr/local/vitasdk
./build.sh                 # -> build/VitaDrive.vpk
tests/run_tests.sh         # host tests: image detection, the USB drive stack with a fake host, the web UI
python3 tools/check_imports.py <vita-headers> build/vitadrive.elf build/vitadrive_msc.elf
```

`build.sh` also checks that every ELF segment starts on a page (`tools/check_segments.py`):
the Vita loads segments at page boundaries, so a segment starting mid-page breaks data alignment.

The app is built without newlib (only system libraries), which keeps it small.
DSPicoDrive's web code is copied in with `tools/vendor_web.py`.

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
