/* media: see media.h */
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <pspumd.h>
#include <string.h>

#include "media.h"
#include "psp_msc.h"
#include "vfat_core.h"

enum { M_NONE, M_UMD, M_FLASH };

static int g_kind = M_NONE;
static SceUID g_fd = -1;
static int g_part;
static u32 g_flash_blocks[4];
/* ------------------------------------------------------------- UMD */

/* umd0: is a block device addressed in 2048-byte sectors. */
static int umd_sectors(void *ctx, uint32_t lba, void *buf, uint32_t count)
{
    SceUID fd = *(SceUID *)ctx;
    if (sceIoLseek32(fd, lba, PSP_SEEK_SET) < 0)
        return -1;
    int r = sceIoRead(fd, buf, count);
    return r < 0 ? r : 0;
}

static int umd_read(void *ctx, uint32_t lba, uint8_t *buf, uint32_t count)
{
    return vc_read(umd_sectors, ctx, lba, buf, count);
}

/* A host that never polls (Android: nothing checks a USB disk for new media)
 * stays on "no medium" forever. If it hasn't asked within a few seconds of the
 * medium arriving, drop off the bus and reconnect: it then sees a new drive. */
static void make_host_notice(void)
{
    if (!msc_wait_medium_seen(3000))
        msc_reconnect();
}

int media_umd_attach(void)
{
    media_detach();
    g_fd = sceIoOpen("umd0:", PSP_O_RDONLY, 0);
    if (g_fd < 0)
        return g_fd;

    pspUmdInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    uint32_t type = sceUmdGetDiscInfo(&info) >= 0 ? info.type : 0;

    int r = vc_build(umd_sectors, &g_fd, type);
    if (r < 0) {
        sceIoClose(g_fd);
        g_fd = -1;
        return MEDIA_ERR_BUILD + r;
    }

    msc_backend_t be = {
        .info = { .blocks = vc_total_sectors(), .writable = 0 },
        .read = umd_read, .write = NULL, .ctx = &g_fd,
    };
    g_kind = M_UMD;
    msc_attach(&be);
    make_host_notice();
    return 0;
}

/* ----------------------------------------------------------- flash */

/* lflash0:0,N is byte addressed (offsets and lengths in bytes). */
static int flash_read(void *ctx, uint32_t lba, uint8_t *buf, uint32_t count)
{
    SceUID fd = *(SceUID *)ctx;
    if (sceIoLseek(fd, (SceOff)lba * MSC_BLOCK, PSP_SEEK_SET) < 0)
        return -1;
    int want = (int)(count * MSC_BLOCK);
    return sceIoRead(fd, buf, want) == want ? 0 : -1;
}

static int flash_write(void *ctx, uint32_t lba, const uint8_t *buf, uint32_t count)
{
    SceUID fd = *(SceUID *)ctx;
    if (sceIoLseek(fd, (SceOff)lba * MSC_BLOCK, PSP_SEEK_SET) < 0)
        return -1;
    int want = (int)(count * MSC_BLOCK);
    return sceIoWrite(fd, buf, want) == want ? 0 : -1;
}

int media_init(void)
{
    static u8 info[0x44] __attribute__((aligned(64)));
    char dev[] = "lflash0:0,0";
    for (int i = 0; i < 4; i++) {
        dev[10] = (char)('0' + i);
        SceUID fd = sceIoOpen(dev, PSP_O_RDONLY, 0);
        if (fd >= 0) {
            if (sceIoIoctl(fd, 0x0003d001, NULL, 0, info, sizeof(info)) >= 0)
                g_flash_blocks[i] = *(u32 *)&info[0x14];     /* from PRO's usbdevice */
            sceIoClose(fd);
        }
    }
    return 0;
}

int media_flash_available(int part)
{
    return part >= 0 && part < 4 && g_flash_blocks[part] != 0;
}

int media_flash_attach(int part)
{
    media_detach();
    if (!media_flash_available(part))
        return MEDIA_ERR_NOFLASH;

    /* The PSP must not use the filesystem while the host writes it. */
    char fs[] = "flash0:", blk[] = "lflash0:0,0";
    fs[5] = blk[10] = (char)('0' + part);
    int r = sceIoUnassign(fs);
    if (r < 0 && r != (int)0x80020321 /* NODEV: not assigned */)
        return r;

    g_fd = sceIoOpen(blk, PSP_O_RDWR, 0);
    if (g_fd < 0) {
        int e = g_fd;
        g_part = part;
        g_kind = M_FLASH;              /* so media_detach reassigns */
        g_fd = -1;
        media_detach();
        return e;
    }

    msc_backend_t be = {
        .info = { .blocks = g_flash_blocks[part], .writable = 1 },
        .read = flash_read, .write = flash_write, .ctx = &g_fd,
    };
    g_part = part;
    g_kind = M_FLASH;
    msc_attach(&be);
    make_host_notice();
    return 0;
}

/* -------------------------------------------------------------- common */

void media_detach(void)
{
    if (g_kind == M_NONE)
        return;
    msc_attach(NULL);                  /* waits for any command in flight */

    /* Make sure the host notices before anything else is attached, or it
     * keeps the old volume mounted. If it hasn't polled within a few
     * seconds, drop off the bus and reconnect, which always works. */
    if (!msc_wait_removal_seen(4000))
        msc_reconnect();
    if (g_fd >= 0)
        sceIoClose(g_fd);
    g_fd = -1;
    vc_invalidate();

    if (g_kind == M_FLASH) {
        /* Same assignments the firmware makes at boot: flash0 read-only. */
        char fs[] = "flash0:", blk[] = "lflash0:0,0", fat[] = "flashfat0:";
        fs[5] = blk[10] = fat[8] = (char)('0' + g_part);
        sceIoAssign(fs, blk, fat, g_part == 0 ? IOASSIGN_RDONLY : IOASSIGN_RDWR, NULL, 0);
    }
    g_kind = M_NONE;
}

int media_ms_present(void)
{
    int st = 0;
    return sceIoDevctl("mscmhc0:", 0x02025806, NULL, 0, &st, sizeof(st)) >= 0 && st == 1;
}
