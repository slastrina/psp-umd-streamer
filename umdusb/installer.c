/* installer: see installer.h */
#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <pspsysmem.h>
#include <string.h>

#include "installer.h"

#define MAX_PRX     (256 * 1024)
#define MAX_PLUGINS (8 * 1024)

/* flash0 is normally mounted read-only; remount it for the duration. */
static int flash0_assign(int rw)
{
    sceIoUnassign("flash0:");
    return sceIoAssign("flash0:", "lflash0:0,0", "flashfat0:",
                       rw ? IOASSIGN_RDWR : IOASSIGN_RDONLY, NULL, 0);
}

static int read_all(const char *path, char *buf, int cap)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return fd;
    int n = sceIoRead(fd, buf, cap);
    sceIoClose(fd);
    return n;
}

static int write_all(const char *path, const char *buf, int len)
{
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0)
        return fd;
    int n = sceIoWrite(fd, buf, len);
    sceIoClose(fd);
    return n == len ? 0 : (n < 0 ? n : -1);
}

static char *ualloc(SceUID *blk, int size)
{
    *blk = sceKernelAllocPartitionMemory(2, "umdusb_inst", PSP_SMEM_Low, size, NULL);
    return *blk >= 0 ? sceKernelGetBlockHeadAddr(*blk) : NULL;
}

int installer_installed(void)
{
    SceIoStat st;
    return sceIoGetstat(INSTALL_PRX, &st) >= 0;
}

int installer_install(const char *src_prx)
{
    SceUID b1 = -1, b2 = -1, b3 = -1;
    char *prx = ualloc(&b1, MAX_PRX);
    char *chk = ualloc(&b2, MAX_PRX);
    char *plg = ualloc(&b3, MAX_PLUGINS + 64);
    int r = -1;
    if (!prx || !chk || !plg)
        goto out;

    int len = read_all(src_prx, prx, MAX_PRX);
    if (len <= 0 || len >= MAX_PRX || memcmp(prx, "\x7F" "ELF", 4) != 0) {
        r = len < 0 ? len : -2;                        /* missing or not a PRX */
        goto out;
    }

    if ((r = flash0_assign(1)) < 0)
        goto out;

    r = write_all(INSTALL_PRX, prx, len);
    if (r == 0 && (read_all(INSTALL_PRX, chk, MAX_PRX) != len || memcmp(prx, chk, len) != 0))
        r = -3;                                        /* verify failed */

    if (r == 0) {
        /* Add our line to PLUGINS.TXT, keeping whatever is already there. */
        int n = read_all(INSTALL_PLUGINS, plg, MAX_PLUGINS);
        if (n < 0) n = 0;
        plg[n] = 0;
        if (!strstr(plg, "flash0:/kd/umdusb.prx")) {
            if (n > 0 && plg[n - 1] != '\n') { plg[n++] = '\r'; plg[n++] = '\n'; }
            memcpy(plg + n, INSTALL_LINE "\r\n", sizeof(INSTALL_LINE "\r\n") - 1);
            n += sizeof(INSTALL_LINE "\r\n") - 1;
            r = write_all(INSTALL_PLUGINS, plg, n);
        }
    }
    flash0_assign(0);

out:
    if (b1 >= 0) sceKernelFreePartitionMemory(b1);
    if (b2 >= 0) sceKernelFreePartitionMemory(b2);
    if (b3 >= 0) sceKernelFreePartitionMemory(b3);
    return r;
}

int installer_uninstall(void)
{
    SceUID b = -1;
    char *plg = ualloc(&b, 2 * (MAX_PLUGINS + 64));
    if (!plg)
        return -1;
    char *out = plg + MAX_PLUGINS + 64;

    int r = flash0_assign(1);
    if (r >= 0) {
        int n = read_all(INSTALL_PLUGINS, plg, MAX_PLUGINS);
        if (n > 0) {
            /* Drop every line that mentions umdusb.prx. */
            plg[n] = 0;
            int o = 0;
            for (char *line = plg; *line; ) {
                char *end = strchr(line, '\n');
                int ll = end ? (int)(end - line) + 1 : (int)strlen(line);
                char save = line[ll];
                line[ll] = 0;
                if (!strstr(line, "umdusb.prx")) {
                    memcpy(out + o, line, ll);
                    o += ll;
                }
                line[ll] = save;
                line += ll;
            }
            r = o > 0 ? write_all(INSTALL_PLUGINS, out, o) : sceIoRemove(INSTALL_PLUGINS);
        }
        if (installer_installed())
            sceIoRemove(INSTALL_PRX);
        flash0_assign(0);
    }
    sceKernelFreePartitionMemory(b);
    return r < 0 ? r : 0;
}
