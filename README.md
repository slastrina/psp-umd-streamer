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

## Why it exists

The plugin is built to run **headless**: a PSP that goes from power to USB
with no interaction at all. Plug it in, it boots straight into the bridge
(no XMB, no menus, no Memory Stick), and the disc in its drive appears on
your computer. No screen and no buttons are needed. The status screen,
update mode and the other buttons are conveniences for a PSP that still has
them, not requirements.

The target is a trimmed PSP-2000 board inside a small 3D-printed case, USB
powered, that behaves like a UMD drive for your computer. The plugin works
on a normal PSP today.

**Building the drive:** [enclosure/](enclosure/) has the printable case
(STLs and the Blender script that generates them) and a guide to trimming
the PSP, wiring the power button and putting it together.

<img src="enclosure/renders/finished-top.jpg" alt="The finished build: a trimmed PSP-2000 in a 3D-printed case, UMD door up" width="100%">

<img src="docs/images/screens.png" alt="Three status screens: waiting for a disc, a disc ready on USB, and update mode with flash0 on USB" width="100%">

## What the computer sees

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

## Download

Get the zips from [Releases](https://github.com/slastrina/psp-umd-streamer/releases):

| Zip | For |
|---|---|
| `umdusb-<v>-eboot.zip` | Running it from the Memory Stick under ARK. Nothing on the PSP changes. |
| `umdusb-<v>-flash0.zip` | Installing it in flash0 so the PSP boots straight into it. Read its `INSTALL.txt` first. |

> [!WARNING]
> Writing to flash0 changes the PSP's firmware partition and can stop it
> booting. Only do it with a recovery option (Pandora battery, DC10, Baryon
> Sweeper) and a flash0 backup. The EBOOT's built-in flash0 installer
> (hold △) is **experimental and untested: use it at your own risk.**

**Requirements:** ARK-4/ARK-5. Booting straight into it from flash0 also
needs ARK's custom IPL, which only some boards support (PSP-1000 and early
PSP-2000: TA-085, TA-088v1/v2).

## Using it

| Button | What it does |
|---|---|
| none | The bridge. It works with no buttons at all. |
| **HOME** | Update mode: cycles Memory Stick (if inserted) → flash0 → flash1 → flash2 → flash3 → back to the bridge. Each appears on the computer read-write. |
| **SELECT** | Show or hide diagnostics. |
| **L**, held about 1 s after power-on | Skip the plugin and boot the normal XMB. Don't hold the power switch: holding it forces the PSP off. |
| **△ / □** held 3 s (EBOOT only) | Install to / remove from flash0. Experimental. |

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
make package VERSION=v0.6   # the two release zips, in build/
```

Most of the logic (`vfat_core`, `msc_scsi`, `png_mini`, the UI) builds and is
tested on the Mac. CI builds in the `pspdev/pspdev` container on every push.
Pushing a `v*` tag publishes a release.

## Credits

- [PRO CFW](https://github.com/MrColdbird/procfw)'s `usbdevice`, the origin of the virtual FAT volume technique (GPL-3.0).
- [psplink](https://github.com/pspdev/psplinkusb)'s `usbhostfs`, the reference for the USB bus driver setup (BSD).
- [ARK](https://github.com/PSP-Arkfive/ARK-5), which loads the plugin, and [pspdev](https://github.com/pspdev) for the toolchain.

Licensed under the [GPL-3.0](LICENSE). More of my projects at **[iokig.com](https://iokig.com)**.
