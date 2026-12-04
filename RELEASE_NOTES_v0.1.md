**⚠️ Beta software: use at your own risk.** VitaDrive is early, experimental homebrew. It loads kernel modules while it runs and writes to disk images over USB; bugs could corrupt data or images. Keep backups of anything important.

VitaDrive is the PS Vita port of [DSPicoDrive](https://github.com/v-man92-commits/DSPicoDrive). It turns a PS Vita into a USB drive: it mounts disk-image files from `ux0:images/` as a USB disk or a CD/DVD drive on a PC or Xbox, and you can control it from a phone's browser over WiFi.

### Features
- Disk images (`.img` etc.) as a USB disk, read/write or read-only: FAT16/32, exFAT, original Xbox FATX and anything else the PC/Xbox can use
- `.iso` as a CD/DVD drive, `.bin`/`.cue` as a CD drive (audio and mixed mode, CD-Text from a `.cdt` file or the cue's TITLE/PERFORMER lines)
- Eject from the PC like a real drive, ✕ on the Vita puts the disc back
- Create blank images (8 MB Xbox memory unit up to 64 GB, or a custom size) and delete images; deleting a BIN/CUE removes its `.bin`/`.cdt` files too
- Details of the highlighted image (format, sectors, how it mounts)
- Phone/web control: PIN-protected page, the same as DSPicoDrive's
- Its own USB mass-storage driver, running DSPicoDrive's drive code on the Vita's USB hardware; nothing is installed in taiHEN's config

### Install
1. Needs HENkaku / h-encore / Enso with taiHEN (firmware 3.60–3.74).
2. Install `VitaDrive.vpk` with VitaShell.
3. Put images in `ux0:images/` (for a BIN/CUE: the `.cue` with its `.bin`/`.cdt` files).
4. Turn off VitaShell's USB mode if it's on, start VitaDrive, connect the USB cable, highlight an image and press ✕.
5. For phone control: connect the Vita to WiFi; the address and PIN are shown at the top of the screen.

### Tested on hardware
PS Vita with Windows: FAT16/FAT32 images (read/write), FATX in FATXplorer, ISO as CD/DVD (including a 6 GB Windows 11 ISO), BIN/CUE with audio and CD-Text, eject and reinsert, web UI, creating and deleting images. Copies at about 3 MB/s (TeraCopy).

### Known limits
- Original Xbox not tested yet.
- One image at a time; VitaDrive must stay open while an image is mounted (the PS button is locked meanwhile).
- New images are written in full, at the memory card's speed (about 10 MB/s: 4 GB takes about 7 minutes).
