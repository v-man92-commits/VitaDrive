# VitaDrive: next steps (updated 2026-12-17 14:40)

## Where things stand

| Item | Status |
|---|---|
| Repo | github.com/v-man92-commits/VitaDrive |
| Toolchain | VitaSDK can't be downloaded in Claude's workspace, so Claude built a compatible one from source (vita-toolchain + libelf + libzip, stubs from vita-headers, xPack GCC 14 for Cortex-A9). It builds VitaShell's own usbdevice module correctly. `build.sh` also works with a normal VitaSDK. |
| USB route (feasibility) | **FAT32 image mounts as a USB disk (log 18:32: the PC read the boot sector, FATs and root folder).** 4 GB FAT32 IMAGE_02.img also mounts (Windows read it and wrote its dirty flag). **The built-in driver's CD-ROM mode fails before it even opens the file (start error 80244116)**, so CD/DVD needs stage 2 (own USB driver). **FATX (IMAGE_03) mounts with the size fix** (log 19:20); ✅ **FATXplorer works with it** (19:39); the original Xbox is still to check. The Vita's built-in USB storage driver (VitaShell's USB mode) serves a file path as a USB disk (type 0) or CD-ROM (type 5). |
| Stage 1 test build | `VitaDrive.vpk` (app + kernel helper). Host tests pass (22 checks); every system function it calls is in the VitaSDK NID database. No emulator test possible: Vita3K can't run taiHEN/kernel plugins or USB. |

## Stage 2 status: ✅ working on Windows (build 04Dec-0754)

Disk images (read/write), ISO as a CD/DVD drive and BIN/CUE all work through VitaDrive's own driver.

## To do now (you)
- **Lubuntu boot:** ✅ booted fine on build 17Dec-1423 (14:35). The first try panicked; this build only changed the log, so the panic may come back now and then. If it does: install this build, boot the Lubuntu ISO again (mounted with ✕/△ as before). When it panics: **photo of the panic screen** (the lines above "Kernel panic"), then SELECT on the Vita and send `ux0:data/VitaDrive/log.txt` (it now ends with the last USB events, with timestamps). If you can, also the Windows check: copy `casper\*.squashfs` off the Vita-mounted ISO and compare it with the same file from the ISO on the PC (TeraCopy Verify or `certutil -hashfile <file> SHA256`).
- **Write speed (build 04Dec-15xx):** stop the 28 GB copy, eject in Windows, unmount (○), exit VitaDrive, install the new VPK, **reboot the Vita** (the old USB module stays loaded until a reboot), then copy again (TeraCopy can skip files already copied). Note the MB/s, and after the copy: eject, unmount, mount again, check files (TeraCopy "Verify" is best).
0. **Install this build (04Dec-13xx) and create an image on the Vita again** (START → Create...). Your crash was on build 04Dec-1110; the v0.1 build from 12:00 had the same bug, so don't publish that VPK: use this one for the release.
1. **Original Xbox** with a FATX image (✕).
2. Check the v0.1 release page on GitHub (notes + VitaDrive.vpk).

## Done: stage 2 checks
- ✅ Web UI works well (04 Dec 10:41).
- ✅ 6 GB Windows 11 ISO mounts as a DVD drive with no issues (13:16): images over 4 GB and DVD-size ISOs work.
- ✅ On-device details / create / delete work (11:41). Speed 3 MB/s in TeraCopy: fine for you (11:41).
- ✅ Image creation works, no lock-up (build 04Dec-1051): 4095 MB in 388 s = 10 MB/s, about the memory card's write speed.
- ✅ CD-Text works (10:48, build 04Dec-08xx).
- ✅ Eject on the PC, then ✕ to reinsert (04 Dec 08:02).
- Speed: 2.0 MB/s in TeraCopy (build 04Dec-0754): too slow, see change log.
- CD-Text titles didn't show (build 04Dec-0754), see change log.

## Earlier stage 2 test list

Restart the Vita first, install VitaDrive.vpk. ✕ now uses VitaDrive's own USB driver.
1. **FAT32 image, ✕:** drive appears on Windows? Copy a file on/off, eject from Windows (should work now), ✕ to reinsert, ○ to unmount. Speed?
2. **ISO, ✕:** a CD/DVD drive with the ISO's files?
3. **BIN/CUE** (e.g. the Disney one: .cue + .bin + .cdt in ux0:images/): ✕ → CD drive; data track readable, audio tracks play (e.g. in Windows Media Player / a CD ripper), CD-Text titles?
4. **FATX image, ✕:** FATXplorer, then the **original Xbox**.
5. After each: the screen's status line + `ux0:data/VitaDrive/log.txt`. If it crashes: the crash dump.
If nothing appears on the PC at all: photo of the screen (USB line) and the log.

## Done: stage 1 tests

Setup:
1. Install `VitaDrive.vpk` with VitaShell.
2. Copy a few images to `ux0:images/` (use **copies**). Good test set:
   - a FAT32 `.img` (e.g. one made by DSPicoDrive and formatted on the PC),
   - a FATX image (Xbox memory unit, e.g. SKELE-KEY-XBOX.img),
   - an `.iso`.
3. If VitaShell's USB mode is on, turn it off. Close VitaShell.
4. Start VitaDrive, plug the Vita into the PC.

Tests (after each: press ○ to unmount; the log is saved to `ux0:data/VitaDrive/log.txt`):
1. **FAT32 image, ✕:** does a drive appear on Windows with the image's files? Copy a file to it and back. Speed?
2. **FATX image, ✕** then (after ○) **□:** does Windows see a disk of the right size (FATXplorer)? Then the same on the **Xbox** with □.
3. **ISO, △:** does a CD/DVD drive appear with the ISO's files?
4. Anything that fails: the status lines on screen show the result codes. Send a photo of the screen and the log file.

If the Vita freezes: hold power to turn it off. Nothing is installed permanently: the kernel helper is only loaded while VitaDrive has an image mounted (no config.txt changes).

## Next development steps (me)

1. Fix whatever the stage 2 test shows.
2. **Stage 2 (built, testing):** own USB mass-storage plugin on `SceUdcd` (the API udcd-uvc and vitastick use): bulk-only transport + SCSI, reusing DSPicoDrive's MSC/CD code (READ TOC, READ CD, audio tracks, DVD profile, CD-Text). Needed for BIN/CUE and mixed-mode CDs; also gives full control for the Xbox.
3. App: DSPicoDrive-style UI (image details, create images, safety checks), then web/phone control over the Vita's WiFi.

## Known limits (stage 1)

- Ejecting from Windows/FATXplorer had issues (19:39). The built-in driver decides how it answers eject requests; stage 2's own driver will handle eject like DSPicoDrive does. Until then: unmount with ○ on the Vita after closing FATXplorer.
- One image at a time; the app must stay open while mounted (don't suspend).
- CD-ROM mode: probably ISO only (2048-byte sectors); BIN/CUE needs stage 2.
- The path patch offset (0x1738) is the one VitaShell uses; it assumes the same driver version VitaShell supports (3.60–3.74).

## Change log

* **2026-12-17 14:40:** Lubuntu ISO boot worked on build 17Dec-1423. Nothing in the drive changed since the panic (only the log), so the first failure was intermittent or outside VitaDrive; the new log will show it if it happens again.

* **2026-12-17 14:45:** **Lubuntu ISO boot ended in a kernel panic.** Your log: the drive refused nothing and had no read errors; it survived three USB resets (BIOS, boot loader, Linux) and Linux recognised it as a DVD and started reading. The log then stops because only the first 400 USB events of each connection were kept, so the failure itself wasn't recorded. Now every USB event also goes into a ring of the most recent ones (24 KB, about 300-400 events) with a timestamp in seconds, added at the end of log.txt as "last USB events": the log always ends with what happened just before a failure, and gaps show any long waits. The log code moved to msc/vd_log.c with a host test (8 checks: ring wrap, order, whole lines, timestamps, buffer limits).

* **2026-12-04 15:55:** **Write speed.** Copying 28 GB onto the 32 GB Ventoy image ran at 0-290 KB/s (15:35). Every 32 KB piece from the PC was written to the memory card on its own, and the next piece waited for it; the card is far slower with small writes (image creation with 4 MB writes: ~10 MB/s). Now the USB module collects pieces that follow on from each other in a 1 MB write cache and writes them as one. Held data is written out before anything that could depend on it: a read overlapping it, a write elsewhere, any other command from the PC (sync cache, eject, test unit ready, ...), 100 ms without writes, a disconnect, unmounting. While data is held the drive reports "not safe to unmount" like unsynced writes. A failed deferred write counts as an I/O error. Host tests: 2 MB sequential = 8 card writes instead of 64, overlapping reads see new data, 600 random reads/writes checked against a model, everything on the card after unmount; breaking the overlap flush on purpose makes 3 checks fail.

* **2026-12-04 14:05:** Each image type has its own colour in the list (and in the details line): discs warm (ISO yellow, UDF tan, Xbox game disc lime, Audio CD pink, mixed-mode orange, data CD pale yellow), PC disks white/blue (FAT12 grey-blue, FAT16 white, FAT32 light blue, exFAT blue, NTFS lavender), Xbox green (FATX green, Xbox HDD teal, XTAF bright green), partitioned salmon (MBR) / aqua (GPT), blank grey, unknown or broken red. README screenshots updated.

* **2026-12-04 13:20:** The Vita could go into auto-standby while a big image was being created (it was only kept awake while mounted), stopping the creation. Now it stays awake while creating too. (Your 32 GB test on build 1310: keep auto-standby off or press a button now and then.)

* **2026-12-04 13:20:** Your crash dumps (creating an image on the Vita, build 04Dec-1110): data abort on the "New image: name" screen, in the loop that trims spaces from the name. The compiler made it a NEON vector load that assumes the name buffer is 8-byte aligned; on the Vita it was at ...d3c (only 4-aligned). Root cause in Claude's self-built toolchain: the linker started the data segment mid-page (0x15074) and the Vita loads every segment at a page boundary, so all data in the app and modules sat 4 bytes off the alignment the compiler assumed. This build links with a script that starts the data segment on a page (as the official VitaSDK does), and the build now fails if any segment isn't page aligned (tools/check_segments.py; it flags the 1110 build). Two of the four dumps were .tmp files cut off mid-write and unreadable; the two complete ones are identical.

* **2026-12-04 12:00:** **v0.1 release prep:** version 0.1 (title, web page, app info), "test" dropped; the □ built-in driver (stage 1) hidden (still in the source behind -DVD_STAGE1); footer shows SELECT: save log; a BIN/CUE is listed at its disc size (its .bin files) instead of the .cue's size, which also stops tiny .cue files being refused as "too small"; the web page says ux0:images and how creating works on the Vita. README rewritten with screenshots (the Vita screens rendered from VitaDrive's own drawing code, the web page from the host test server). Release notes: RELEASE_NOTES_v0.1.md.

* **2026-12-04 11:30:** DSPicoDrive's on-device features: **START menu** (create, delete, save log, web UI on/off, exit); **create a new image on the Vita** (DSPicoDrive's size presets from 8 MB to 64 GB, only those that fit the free space; custom size; name editor with IMAGE_NN default); **delete with confirmation**; **image details** under the list. **Deleting a BIN/CUE** (on the Vita or from the web page) now also deletes its .bin/.cdt files, like DSPicoDrive, except files another .cue in the folder also uses. Screens checked by rendering them on the Linux host (VitaDrive's own drawing code with the system calls stubbed).

* **2026-12-04 11:02:** Your test (build 04Dec-1051): image creation works: TEST.img, 4095 MB in 388 s (10 MB/s), listed as Blank. That is the memory card's own write speed, so writing zeros can't go much faster; the only quicker route (not writing the data) is the one that locked the Vita up.

* **2026-12-04 10:55:** Your test of the 10:45 build: creating an image stuck at 0%, then **the Vita locked up**. Setting the file's size in one step (seek past the end + write one byte) hangs the Vita's file system. That's gone completely: creation writes zeros again (the way that worked), but in its own thread with 4 MB writes, so it runs at the memory card's speed instead of 1 MB per screen frame. Lesson noted in the code: never seek past the end of a file on ux0:.

* **2026-12-04 10:49:** ✅ CD-Text confirmed working (your 10:48 message). The extra CD-Text log lines from the 10:55 build stay in as diagnostics.

* **2026-12-04 10:45:** **Image creation:** it wrote zeros over the whole image, 1 MB per screen frame, so it ran at below the memory card's write speed (a few GB took minutes). Now it runs in its own thread and first tries the quick way: set the full size in one step, then blank only the first and last MB (partition tables / boot sectors; the PC formats the rest, as with any new disk). If the Vita refuses that, it falls back to writing zeros (at full card speed now). The status line reports the time and which way was used. **CD-Text:** the drive side passes its host test (READ TOC returns the packs), so the question is whether the Vita build gets the text and whether the PC asks for it. The log now records the CD-Text size when a disc mounts ("disc: N tracks, CD-Text X bytes") and every CD-Text request from the PC ("READ TOC CD-Text requested"), even after the 400-event trace limit.

* **2026-12-04 08:25:** **Web UI** (DSPicoDrive's page and API code, vendored unchanged except "DS" → "Vita" wording and no "share whole SD card" button), on the Vita's network library (BSD socket calls mapped to sceNet, select() done with sceNet's epoll), with a bridge to the app so web actions use the same code as the buttons. Port 80, falling back to 8080. New images are written in 1 MB steps per frame so the app and page keep responding (○ cancels). L turns the web UI on/off. Host test: the real web code + VitaDrive's bridge driven like a browser (21 checks). **Speed:** the drive moved data in 8 KB USB requests, each a round trip through the Vita's USB stack and a file read: now 32 KB per request (fewer, bigger transfers); host test covers a 100-sector read across several of them. **CD-Text:** VitaDrive (like DSPicoDrive) only used a `.cdt` file; most rips only have TITLE/PERFORMER lines in the cue, so those are now turned into CD-Text (album + track titles and performers, with the size-info packs readers expect). Host test checks the packs' CRCs, the album title, and READ TOC returning them.

* **2026-12-04 08:05:** Your test (build 04Dec-0754): ✅ **everything works**: the BIN/CUE and the ISO appear as CD/DVD drives (Windows went through its whole CD/DVD start-up: GET CONFIGURATION, READ DISC STRUCTURE, READ TOC, reads), and the FATX image as a disk (11816 sectors read). REPORT KEY (DVD copy protection) is refused as on any drive without CSS and Windows carries on. Two READ(10)s on the BIN/CUE failed (likely Windows probing the audio area, where data reads fail on real drives too) - to look at if anything misbehaves.

* **2026-12-04 08:10:** Your test (build 04Dec-0748): ✅ **disk images work with the VitaDrive driver** (IMAGE_01 appeared and was written to). ISO and BIN/CUE: Windows talked to the CD drive for a while (INQUIRY, GET EVENT STATUS, GET CONFIGURATION...), then reset it; after the reset its first command was REPORT KEY (DVD copy protection), which a CD/DVD drive without CSS refuses. Refusing a command that expects data meant stalling, and SceUdcd cancels the status queued behind a stall (log: "IN done rc -3"), so Windows reset again, over and over ("briefly a DVD drive" when unmounting). Now the IN endpoint is never stalled: the data stage is ended with a short or zero-length packet and the status follows (allowed by the BOT spec, Linux's gadget does it). The trace was also cut off at 80 events, hiding why the first reset happened: now 400 per connection, failed commands always logged, log 64 KB.

* **2026-12-04 08:00:** Your log (build 04Dec-0742): commands now get through: Windows sent INQUIRY twice (answered), then READ FORMAT CAPACITIES; it asks for more bytes than that returns, so TinyUSB stalls the IN endpoint and waits for the host's CLEAR_FEATURE(HALT) before sending the status. SceUdcd never passes that request on, so the status was never sent and Windows reset the device (nothing in Disk Management). Same problem TinyUSB already works around for the CXD56: the halt is treated as cleared at once and the status queued; and when the data already ended with a short packet no stall is sent at all (as Linux's USB gadget does). Trace now also shows how many bytes the host asked for per command.

* **2026-12-04 07:50:** Your log (build 04Dec-0712): progress: the USB thread runs and the PC configures the drive every time (high speed), then gives up and detaches; one stall per connection and nothing read. Most likely cause: the receive request for the PC's first command asked for exactly 31 bytes; PSP/Vita USB drivers receive bulk data in whole 512-byte packets. Now receives are made in 512-byte multiples. The log also traces the first 80 USB events of each connection (commands, transfers, stalls), so the next log shows exactly what happens.

* **2026-12-04 07:20:** Your test (build 03Dec-2212): Windows played the connect sound but no drive appeared. The log shows why: the host did configure the device (the driver's attach callback ran, high speed), but "USB thread: ffffffff": the thread that answers the PC couldn't be created, because ImageDisk creates it during the first mount, inside a syscall from the app. Now the thread is created when the module loads and waits until the first mount wakes it, and the syscalls switch to kernel context (ENTER_SYSCALL) as other Vita plugins do.

* **2026-12-03 22:20:** **Stage 2 test build**: VitaDrive's own USB drive driver. `vitadrive_msc.skprx` = TinyUSB's MSC class (DSPicoDrive's patched copy) + DSPicoDrive's ImageDisk/OpticalDrive (unchanged, vendored) on the Vita's SceUdcd (vd_usbd.c, modelled on xerpi's udcd-uvc), images read/written with kernel file I/O (vd_files.c: one file, or a BIN/CUE's .bin files back to back, each padded to 512 bytes like DSPicoDrive). App: lists .cue sheets (hides their .bin/.cdt), mounts through the new driver (✕ / △), status line (USB state, MB read/written, errors), reinsert after eject, unmount guard. Host tests: whole stack with a fake USB host (27 checks: disk read/write, ISO as CD/DVD, two-file BIN/CUE TOC and READ CD across files). Toolchain checks: all imports in the NID db. Not testable here: the SceUdcd part (needs the Vita).

* **2026-12-03 19:41:** Hardware: ✅ **Writing works**: a file copied onto a FAT image from Windows was still there after unmounting and mounting again. Only the original Xbox test is left for stage 1.

* **2026-12-03 19:39:** Hardware: ✅ **FATX image works in FATXplorer** through VitaDrive. Left for stage 1: the original Xbox.

* **2026-12-03 19:20:** Your log (build 03Dec-1855): **FATX IMAGE_03 mounted with the size fix**: the driver's probe got the faked boot sector (524288 sectors = 256 MB, correct), accepted it, and from then on the PC read the real image (sector 0 is the FATX superblock again for the PC). Windows then kept re-reading sectors 0, 2 and 64 in a loop (396 reads, nothing further in): that's Windows probing a disk it can't recognise, as expected for FATX. FAT16 IMAGE_01 mounted again too. Stage 1 result so far: the built-in driver handles disk images (FAT16/32, FATX with the fix); discs need stage 2.

* **2026-12-03 19:00:** Your 18:55 log (build 03Dec-1851): **FAT16 (512 MB IMAGE_01) and FAT32 (4 GB IMAGE_02) mount**, and mounting works again after a failed mount (the MTP fix). IMAGE_03 (FATX) failed with 80244112, but it was mounted with ✕, i.e. without the size fix; the log has no □ attempt. ✕ now applies the size fix automatically to anything that isn't a FAT/exFAT image, so FATX gets it without having to remember □.

* **2026-12-03 18:55:** Your 18:51 log (build 03Dec-1845): after the first failed mount every start failed with 80243002 and VitaShell's USB didn't work until a reboot. Cause: that build kept the Vita's own USB (MTP) stopped until VitaDrive exited through START; the stop/restart cycle is what resets the USB controller, and closing the app another way left MTP off. Back to VitaShell's way: MTP stopped for each mount and restarted after it (also after a failed mount); the system's USB takeover stays locked while the app is open; the PS button is locked while an image is mounted. Status line now puts the result codes before the (possibly long) file name.

* **2026-12-03 18:50:** Your 18:45 log is from the build before the 18:40 one (its status lines still run into each other, which the 18:40 build fixed) and the helper was still loaded from an earlier crash (no reboot). The app now shows its build time in the title bar and in the log (e.g. "build 03Dec-1850"), so it's clear which build ran.

* **2026-12-03 18:40:** Your log (18:38): 4 GB FAT32 image mounted twice (the PC read the folders; 2 writes = Windows' dirty flag). IMAGE_03 (FATX?) with ✕ and the Disney .bin: start error 80244112 after reading the first sector (expected without the size fix). ISO with △: start error 80244116 *without opening the file*: the built-in CD-ROM mode refuses file images, so discs (ISO, BIN/CUE) go to stage 2. Fixes: the system no longer takes over the USB port while VitaDrive is open (sceShellUtilLock USB_CONNECTION, as VitaShell does) and the Vita's own USB (MTP) stays off until you exit, instead of coming back after every unmount or failed mount; status lines no longer run into each other in the log.

* **2026-12-03 18:35:** Your log (18:32): **FAT32 IMAGE_01.img mounted as a USB disk**: the driver read the first sector once (its size probe), then the PC read the boot sector, FATs and root folder (25 reads, no writes). **ISO as CD-ROM failed**: the driver read only the ISO's first sector (all zeros on an ISO) and gave up, so the CD-ROM mode also takes the size from that first sector. △ now uses the size fix (the faked sector is only given to that first probe read; the PC's own reads see the real image, as the log confirms for the disk). The log file now keeps the last 40 status lines (it lost the ISO's result codes).

* **2026-12-03 18:40:** Your 18:31 crash (FAT32 mount after a failed ISO mount): the bridge lookup worked (its function addresses were in the dump), but after the failed ISO mount the app unloaded the bridge and then, on the next mount, skipped reloading it because the helper was still marked as loaded, so it called a cleared function pointer. Fixed: the bridge is reloaded for every mount, and the app refuses to mount (instead of crashing) if it isn't bound. The ISO failure's reason is in ux0:data/VitaDrive/log.txt.

* **2026-12-03 18:30:** Your 18:15 crash (mounting an ISO): same place, address 0, now in the call to the bridge module. Linking to the bridge weakly (VitaShell's method) didn't get resolved after the bridge loaded. The app now looks the bridge's three functions up by NID with taiGetModuleExportFunc after loading it, and shows an error instead of crashing if they aren't found.

* **2026-12-03 18:20:** Your 18:10 test: "Kernel helper didn't load: 8002D013" = MODULEMGR_OLD_LIB: the helper was still loaded from the run that crashed (a crash leaves kernel modules loaded until reboot). The app now detects this and uses the already-loaded helper. Also fixed the flickering list: the screen is now double-buffered (it was redrawn into the buffer on display).

* **2026-12-03 18:10:** Crash fix (your 18:01 crash dump: prefetch abort, PC 0, right after loading the kernel helper, in the call to the helper). A program can only use a kernel module's functions if that module was loaded *before* the program; the app loads the helper later, so the call went to address 0. Fixed the way VitaShell does it: a small user module (`module/vitadrive_user.suprx`) is loaded after the helper and passes the calls on; the app links to it weakly. Also fixed the VPK install error 0x8010113D (icon was a 4-bit PNG; the Vita needs 8-bit).

* **2026-12-03 17:45:** Stage 1 feasibility build: app (lists `ux0:images/`, detects FAT/exFAT/NTFS/FATX/XTAF/MBR/GPT/ISO/UDF/Xbox images, mounts via the built-in driver as disk or CD-ROM, on-screen result codes) and kernel helper (path patch, exFAT fix, size fix for non-FAT images on the driver's first read, I/O log). Toolchain bootstrapped from source. Host tests and import check pass.
* **2026-12-03 17:10:** Feasibility research: the built-in driver (`sceUsbstorVStor*`, types FAT and CDROM) reads the image through normal file I/O, so a file path works; it takes the disk size from the first sector (hence VitaShell's exFAT patch). Full control is possible through `SceUdcd` (custom USB device class drivers exist: udcd-uvc webcam, vitastick gamepad).
