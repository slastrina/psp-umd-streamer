/*
 * psp_msc: our own USB mass-storage device (Bulk-Only Transport) built on
 * the PSP's USB bus driver (sceUsbbd*), independent of the Memory Stick
 * stack. Stays connected; media come and go like a card reader.
 */
#ifndef PSP_MSC_H
#define PSP_MSC_H

#include <stdint.h>
#include "msc_scsi.h"

#define MSC_DRIVER_NAME "UMDUSB_MSC"
#define MSC_PID         0x1C8

typedef struct {
    msc_medium_t info;
    /* 512-byte blocks; return 0 or negative. `buf` is 64-byte aligned. */
    int (*read)(void *ctx, uint32_t lba, uint8_t *buf, uint32_t count);
    int (*write)(void *ctx, uint32_t lba, const uint8_t *buf, uint32_t count);
    void *ctx;
} msc_backend_t;

int      msc_register(void);                     /* once, before sceUsbStart */
void     msc_attach(const msc_backend_t *b);     /* NULL = no medium */
/* After msc_attach(NULL): wait (up to timeout) until the host has been told
 * "no medium". Returns 1 if it has (or no host is connected), 0 on timeout. */
int      msc_wait_removal_seen(int timeout_ms);
/* 1 once the host has sent a command since the medium arrived (so it has had
 * "medium may have changed"), or nothing is connected; 0 on timeout. */
int      msc_wait_medium_seen(int timeout_ms);
/* Drop off the bus and come back: forces the host to forget the medium. */
void     msc_reconnect(void);
uint64_t msc_bytes_served(void);
int      msc_host_connected(void);               /* configured by the host */
void     msc_debug(char *l1, char *l2, int n);

#endif
