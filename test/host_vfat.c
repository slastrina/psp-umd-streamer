/*
 * Host test for vfat_core: builds the virtual FAT volume from an ISO file
 * exactly as the PSP would from a UMD, and writes it out as a raw disk image
 * (sparse) so macOS can fsck and mount it.
 *
 *   host_vfat <disc.iso> <out.img> [umd_type]
 */
#include "../umdusb/vfat_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>

static int g_reads, g_read_sectors;

static int iso_read(void *ctx, uint32_t lba, void *buf, uint32_t count)
{
    int fd = *(int *)ctx;
    ssize_t want = (ssize_t)count * UMD_SECTOR;
    ssize_t got = pread(fd, buf, want, (off_t)lba * UMD_SECTOR);
    g_reads++;
    g_read_sectors += count;
    if (got < 0)
        return -1;
    if (got < want)
        memset((char *)buf + got, 0, want - got);   /* past EOF reads as zeros */
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s <disc.iso> <out.img> [umd_type]\n", argv[0]);
        return 2;
    }
    int in = open(argv[1], O_RDONLY);
    if (in < 0) { perror(argv[1]); return 1; }
    uint32_t type = argc > 3 ? (uint32_t)strtoul(argv[3], NULL, 0) : VC_UMD_GAME;

    int r = vc_build(iso_read, &in, type);
    if (r < 0) { fprintf(stderr, "vc_build failed: %d\n", r); return 1; }
    fprintf(stderr, "label=%s extras=%d build_reads=%d\n", vc_label(), vc_extra_count(), g_reads);

    int out = open(argv[2], O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (out < 0) { perror(argv[2]); return 1; }

    /* Odd chunk sizes and offsets exercise both the fast path and the
     * single-sector cache path in vc_read. */
    static const uint32_t chunks[] = { 1, 3, 4, 7, 64, 128, 2048, 5 };
    static uint8_t buf[2048 * 512];
    static const uint8_t zero[2048 * 512];
    uint32_t total = vc_total_sectors(), v = 0;
    unsigned ci = 0;
    g_reads = g_read_sectors = 0;
    while (v < total) {
        uint32_t n = chunks[ci++ % (sizeof(chunks) / sizeof(chunks[0]))];
        if (n > total - v) n = total - v;
        if ((r = vc_read(iso_read, &in, v, buf, n)) < 0) {
            fprintf(stderr, "vc_read(%u,%u) failed: %d\n", v, n, r);
            return 1;
        }
        if (memcmp(buf, zero, n * 512) != 0)
            pwrite(out, buf, n * 512, (off_t)v * 512);
        v += n;
    }
    ftruncate(out, (off_t)total * 512);
    close(out);
    fprintf(stderr, "image written: %u sectors, %d UMD reads (%d sectors)\n", total, g_reads, g_read_sectors);

    fputs(vc_metadata(), stdout);
    return 0;
}
