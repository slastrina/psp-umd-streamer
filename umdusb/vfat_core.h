/*
 * vfat_core: builds a virtual, read-only FAT16 volume on top of a UMD.
 *
 * Volume layout (as seen by the USB host):
 *   /UMD9660.ISO             whole disc image (maps 1:1 onto UMD sectors)
 *   /EXTRAS/metadata.json    disc facts, generated at mount time (RAM)
 *   /EXTRAS/ICON0.PNG ...    files lifted from the disc (map onto UMD sectors)
 *
 * Nothing is copied: ISO and extras are served straight from the disc, only
 * the FAT structures, directories and metadata.json live in memory.
 *
 * This file has no PSP dependencies so it can be unit-tested on the host
 * (see test/). Derived from PRO CFW's usbdevice (GPLv3).
 */
#ifndef VFAT_CORE_H
#define VFAT_CORE_H

#include <stdint.h>

#define VC_SECTOR      512u
#define UMD_SECTOR     2048u

/* Read `count` 2048-byte UMD sectors starting at `lba` into `buf`.
 * Returns >= 0 on success, < 0 on error. */
typedef int (*vc_read_fn)(void *ctx, uint32_t lba, void *buf, uint32_t count);

enum { VC_UMD_UNKNOWN = 0, VC_UMD_GAME = 0x10, VC_UMD_VIDEO = 0x20, VC_UMD_AUDIO = 0x40 };

/* Parse the disc and build the volume. `umd_type` is from sceUmdGetDiscInfo
 * (0 if unknown). Returns 0 or a negative error. */
int vc_build(vc_read_fn rd, void *ctx, uint32_t umd_type);

/* Fill `count` 512-byte volume sectors starting at `vsec`.
 * Returns 0 or a negative error from `rd`. */
int vc_read(vc_read_fn rd, void *ctx, uint32_t vsec, uint8_t *out, uint32_t count);

/* Forget the cached UMD sector (call when the disc changes). */
void vc_invalidate(void);

uint32_t    vc_total_sectors(void);  /* volume size in 512-byte sectors */
const char *vc_label(void);          /* volume label, e.g. "ULJS-00363" */
int         vc_extra_count(void);    /* files in EXTRAS/, metadata.json included */
const char *vc_metadata(void);       /* metadata.json contents */
const char *vc_title(void);          /* PARAM.SFO TITLE (UTF-8, may be empty) */
const char *vc_region(void);         /* "Japan", ... or NULL */
uint64_t    vc_iso_bytes(void);      /* disc image size */

#endif
