/*
 * media: what psp_msc serves to the host.
 *   - the UMD as a virtual FAT volume (vfat_core over umd0:)
 *   - an internal flash partition (lflash0:0,N), read-write, for updates
 */
#ifndef MEDIA_H
#define MEDIA_H

#define MEDIA_ERR_NOFLASH  (-0x100)
#define MEDIA_ERR_BUILD    (-0x200)   /* + vc_build error */

int  media_init(void);                /* probe flash partition sizes */
int  media_umd_attach(void);          /* disc must be activated and ready */
int  media_flash_attach(int part);    /* unassigns flashN: while on USB */
int  media_flash_available(int part);
void media_detach(void);              /* no medium; reassigns flash */
int  media_ms_present(void);          /* a real Memory Stick is inserted */

#endif
