<div align="center">

# UMD-USB Bridge

**Play the UMDs you own in an emulator, streamed straight from the disc in your PSP.**

[![build](https://github.com/slastrina/psp-umd-streamer/actions/workflows/build.yml/badge.svg)](https://github.com/slastrina/psp-umd-streamer/actions/workflows/build.yml)
[![release](https://img.shields.io/github/v/release/slastrina/psp-umd-streamer?sort=semver)](https://github.com/slastrina/psp-umd-streamer/releases)
[![license: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)

<img src="docs/images/hero.png" alt="A handheld showing the bridge's status screen: Demo Disc ready on USB, 1.35 MB/s" width="820">

An [IOKIG](https://iokig.com) project.

</div>

Insert a UMD and your PSP shows up on your computer as a drive holding
`UMD9660.ISO`. Point [PPSSPP](https://www.ppsspp.org) at it and the game
plays, reading straight from the disc in the PSP as it goes. Eject the disc
and the drive empties; insert another game and it comes back. The PSP stays
connected the whole time, like a card reader.

> [!NOTE]
> This is not a ROM tool. Nothing is downloaded and nothing needs to be
> copied: the emulator streams from a real UMD in a real PSP. It's a way to
> play the discs you already own on a bigger screen, with emulator features
> such as upscaling and save states.

It runs as a plugin for [ARK](https://github.com/PSP-Arkfive/ARK-5) custom
firmware, either from the Memory Stick or installed in flash0. Installed in
flash0, the PSP boots straight into it: no XMB, no buttons and no Memory
Stick needed. That's the point: a trimmed PSP-2000 board in a small case,
powered over USB, that is nothing but a UMD drive.

## Video demo

[Watch the full build and demo](https://youtu.be/Vef3ivuBQaE) to see the finished bridge, the USB connection and Slotload launch on a Mac, and the same UMD booting in PPSSPP on an AYN Thor.

- [Mac and Slotload Short](https://www.youtube.com/shorts/ZBE8lJDtKzs)
- [AYN Thor Short](https://www.youtube.com/shorts/hgyE48JZ0oY)
- [Trailer](https://www.youtube.com/shorts/7li-lgbTPf0)

## Getting started

1. [Get the plugin](#1-get-the-plugin): download a release, or build it yourself.
2. [Set up your PSP with ARK-5](#2-set-up-your-psp-with-ark-5) custom firmware.
3. [Try it from the Memory Stick](#3-try-it-from-the-memory-stick).
4. [Install it in flash0](#4-install-it-in-flash0), so the PSP boots straight into it.
5. [See what it does](#5-what-it-does).
6. [Build the drive](#6-build-the-drive): trim a PSP-2000 down and put it in a 3D-printed case.

Steps 1 to 3 change nothing permanent on your PSP. Step 4 writes to its firmware partition, and step 6 is a hardware mod.

## 1. Get the plugin

Download the zips from [Releases](https://github.com/slastrina/psp-umd-streamer/releases):

| Zip | For |
|---|---|
| `umdusb-<v>-eboot.zip` | Running it from the Memory Stick under ARK. Nothing on the PSP changes. |
| `umdusb-<v>-flash0.zip` | Installing it in flash0 so the PSP boots straight into it. Includes a headless build for a PSP with no screen. |

Or build it from source: see [Building](#building) below. `make` produces the same EBOOT and plugin, and `make HEADLESS=1` the build without the status screen.

## 2. Set up your PSP with ARK-5

The bridge is a plugin for [ARK-5](https://github.com/PSP-Arkfive/ARK-5) custom firmware (ARK-4 also works), installed with [FasterARK](https://github.com/PSP-Arkfive/FasterARK). Follow FasterARK's README for the details; in outline:

1. **Update to official firmware 6.60 or 6.61.** Check in Settings > System Settings > System Information, and update if you need to.
2. **Check your board** with PSPident (a homebrew app that reports the motherboard), if you want it to boot straight into the bridge (step 4) or plan to build the drive (step 6). That needs ARK's custom IPL, which only some boards support: **PSP-1000, and PSP-2000 with a TA-085 or TA-088v1/v2 board**. The plugin itself runs on any PSP with ARK.
3. **Install ARK:** download FasterARK, extract it onto the Memory Stick, and run **FasterARK** from the XMB.
4. **Make it permanent:** run **CustomIPL** and install the custom IPL. ARK then loads at power-on with no exploit to run, and no Memory Stick needed.

The custom IPL also gives you a way back if something goes wrong: hold **L while switching on** to boot DC-ARK, ARK's recovery tool, which can reinstall the firmware. Without the custom IPL, recovery needs a Pandora battery or Baryon Sweeper.

## 3. Try it from the Memory Stick

1. Copy the `PSP` folder from `umdusb-<v>-eboot.zip` to the root of the Memory Stick.
2. On the PSP, go to Game > Memory Stick and run **UMD-USB Bridge**.
3. Connect USB to your computer and insert a UMD. A drive named after the game appears, holding `UMD9660.ISO`. Point [PPSSPP](https://www.ppsspp.org) at it and play.

START+SELECT quits back to the XMB. Make sure this works before going on to flash0.

## 4. Install it in flash0

Installed in flash0, the PSP boots straight into the bridge at power-on: no XMB, no menus and no Memory Stick. This is what makes a headless drive possible.

> [!WARNING]
> Writing to flash0 changes the PSP's firmware partition, and a mistake can stop it booting. Only do it with the custom IPL installed (step 2) or another recovery option, and with a backup of flash0.

**First, back up flash0.** Run the bridge from the Memory Stick and press **HOME** until flash0 appears on your computer (update mode). Copy everything on it to a folder on your computer, then eject it.

### Manually (recommended)

This is how the author's drive was set up.

1. Run the bridge from the Memory Stick and press **HOME** until **flash0** appears on your computer, read-write.
2. From `umdusb-<v>-flash0.zip`, copy `flash0/kd/umdusb.prx` to `kd/umdusb.prx` on the drive. For a PSP with no screen, use `headless/umdusb.prx` instead.
3. Open `PLUGINS.TXT` in the root of flash0 and add the line from the zip's `flash0/PLUGINS.TXT`. Keep any lines already there.
4. **macOS:** flash0 has very little free space, and Finder adds hidden files. Copy with `cp -X`, run `dot_clean -m` on the drive, and delete `.fseventsd` before ejecting.
5. Eject the drive on your computer, then switch the PSP off and on. It boots straight into the bridge.

If you also added the plugin to `ms0:/SEPLUGINS/PLUGINS.TXT` while testing, remove that line, or it loads twice when the Memory Stick is in.

### With the built-in installer (experimental)

> [!CAUTION]
> The installer has not been tested yet. Use it at your own risk, and only with a flash0 backup and a way to recover.

Run the bridge from the Memory Stick and hold **△ for 3 seconds**. Wait for "Installed. Reboot to start straight into it.", then reboot. It copies the plugin to flash0 and adds its line to `PLUGINS.TXT`, keeping the lines already there. Hold **□ for 3 seconds** to remove it again.

### Updating, removing and recovering

- **Update:** press HOME until flash0 appears, replace `kd/umdusb.prx`, eject, and power cycle.
- **Skip it for one boot:** hold **L about 1 second after** power-on (not while switching on) to start the normal XMB instead. Don't hold the power switch, which forces the PSP off.
- **Remove it:** delete `kd/umdusb.prx` and its `PLUGINS.TXT` line in update mode, or hold □ in the EBOOT.
- **If it won't boot:** first try skipping it with L. If that doesn't help, hold L while switching on to start DC-ARK and restore flash0 from your backup or reinstall ARK.

## 5. What it does

Insert a UMD and the PSP shows up on your computer as a drive:

```
DEMO-00001/                 the volume is named after the disc's product code
├── UMD9660.ISO             whole disc image
└── EXTRAS/
    ├── metadata.json       title, region, IDs, sizes, PARAM.SFO, ISO header
    ├── ICON0.PNG           XMB icon
    ├── PIC1.PNG            XMB background
    ├── ICON1.PMF / PIC0.PNG / SND0.AT3     when the disc has them
    └── PARAM.SFO
```

- **The drive gets the game's icon** in Finder, and in Explorer through
  `autorun.inf` (which also carries the full title).
- **Nothing is copied first.** The ISO and the extras are mapped onto their
  sectors and read from the disc on demand, at the UMD's own speed (about
  1.2–1.4 MB/s), so loading times feel like the real console.
- **Read-only, FAT,** so it mounts anywhere with no drivers. Video UMDs work
  too.

<img src="docs/images/screens.png" alt="Three status screens: waiting for a disc, a disc ready on USB, and update mode with flash0 on USB" width="100%">

It's built to run **headless**: plug it in, it boots straight into the bridge, and the disc in its drive appears on your computer. The status screen and the buttons are conveniences for a PSP that still has them, not requirements:

| Button | What it does |
|---|---|
| none | The bridge. It works with no buttons at all. |
| **HOME** | Update mode: cycles Memory Stick (if inserted) → flash0 → flash1 → flash2 → flash3 → back to the bridge. Each appears on the computer read-write. |
| **SELECT** | Show or hide diagnostics. |
| **L**, held about 1 s after power-on | Skip the plugin and boot the normal XMB. Don't hold the power switch: holding it forces the PSP off. |
| **△ / □** held 3 s (EBOOT only) | Install to / remove from flash0. Experimental. |

## 6. Build the drive

The point of all this is a PSP that is nothing but a UMD drive: a trimmed PSP-2000 board in a slim 3D-printed case, powered over USB, with one button to switch it on.

<img src="enclosure/renders/finished-top.jpg" alt="The finished build: a trimmed PSP-2000 in a 3D-printed case, UMD door up" width="100%">

[**enclosure/**](enclosure/) has the guide and everything to print:

- Trimming the board and cutting the back chassis down
- The USB power jumper and the power button
- The case's STLs, how to print them, and how to put it together
- Clips for mounting it on a PS Vita or PSP Go
- The Blender script that generates the case, so you can adjust it to your own unit

## How it works

```mermaid
flowchart LR
    UMD[(UMD drive)] -->|umd0: sectors| VFAT[vfat_core<br/>virtual FAT volume]
    VFAT --> MEDIA[media.c]
    FLASH[(flash0-3)] -->|lflash| MEDIA
    MEDIA --> SCSI[msc_scsi<br/>SCSI commands]
    SCSI --> MSC[psp_msc<br/>USB mass storage]
    MSC -->|USB| HOST[Computer]
```

- **`vfat_core.c`** builds a read-only FAT16 volume on the fly from the disc:
  the ISO, `EXTRAS/`, `metadata.json` and the drive-icon files. Only the FAT
  tables, folders and metadata live in memory.
- **`psp_msc.c`** is a USB mass-storage device on the PSP's USB bus driver
  (`sceUsbbdRegister`). Sony's own USB storage driver is built around the
  Memory Stick and serves nothing without one inserted, so the bridge
  doesn't use it.
- **`msc_scsi.c`** behaves like a card reader: "no medium" with no disc,
  "medium changed" after a swap, and it refuses media locking so hosts keep
  noticing ejects.
- **`ui.c`** draws the status screen with the disc's own artwork, decoded by a
  small PNG decoder (`png_mini.c`) using the kernel's inflate.
- **`main.c`** loads as an ARK plugin at boot and stops the XMB from starting.

<details>
<summary><b>metadata.json fields</b></summary>

| Field | Meaning |
|---|---|
| `media` | always `"umd"` |
| `umd_type` | `game`, `video`, `audio` or `unknown` |
| `volume`, `product_code` | e.g. `ULJS-00363` |
| `title` | `PARAM.SFO` TITLE, UTF-8 (may be Japanese) |
| `region` | from the product code's third letter (J/U/E/A/K) |
| `image` | `"UMD9660.ISO"` |
| `assets` | paths by role, relative to the volume root: `icon`, `icon_video`, `overlay`, `background`, `music`. Only roles the disc has are present |
| `disc` | sector count, size, and `UMD_DATA.BIN` split into product, hash, disc number and flags |
| `iso9660` | primary volume descriptor: system, volume, publisher, preparer, application, creation date |
| `param_sfo` | every `PARAM.SFO` key and value |
| `files` | every file on the volume, with its size |

</details>

## Building

macOS (Apple Silicon) with Homebrew:

```sh
brew install libmpc gmp mpfr isl libusb libarchive openssl sevenzip
gh release download latest -R pspdev/pspdev -p 'pspdev-macos-latest-arm64.tar.gz'
tar -xzf pspdev-macos-latest-arm64.tar.gz -C ~       # -> ~/pspdev
```

Always build from the top-level folder:

```sh
make                        # dist/PSP/GAME/UMDUSB/{EBOOT.PBP,umdusb.prx}
make HEADLESS=1             # without the status screen
make test                   # host tests: FAT volume, SCSI layer, PNG decoder
make preview DISC=<folder>  # render the status screens to PNG
make package VERSION=v0.7   # the two release zips, in build/
```

Most of the logic (`vfat_core`, `msc_scsi`, `png_mini`, the UI) builds and is
tested on the Mac. CI builds in the `pspdev/pspdev` container on every push.
Pushing a `v*` tag publishes a release.

## Credits

- [PRO CFW](https://github.com/MrColdbird/procfw)'s `usbdevice`, the origin of the virtual FAT volume technique (GPL-3.0).
- [psplink](https://github.com/pspdev/psplinkusb)'s `usbhostfs`, the reference for the USB bus driver setup (BSD).
- [ARK](https://github.com/PSP-Arkfive/ARK-5), which loads the plugin, and [pspdev](https://github.com/pspdev) for the toolchain.

Licensed under the [GPL-3.0](LICENSE). More of my projects at **[iokig.com](https://iokig.com)**.
