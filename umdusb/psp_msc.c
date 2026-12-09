/*
 * psp_msc: USB mass-storage device (see psp_msc.h).
 *
 * Driver registration follows psplink's usbhostfs (BSD, (c) 2006 James F):
 * padded UsbData descriptor blocks, endpoint 0 = control, 1 = bulk IN,
 * 2 = bulk OUT, attach/detach callbacks, completion callbacks that set an
 * event flag the worker thread waits on.
 *
 * Bulk-Only Transport, per command:
 *   host -> CBW (31 bytes) -> msc_command() -> data IN/OUT -> CSW (13 bytes)
 */
#include <pspkernel.h>
#include <pspsdk.h>
#include <pspusb.h>
#include <pspusbbus.h>
#include <string.h>
#include <stdio.h>

#include "psp_msc.h"

/* event bits */
#define EV_ATTACH  1
#define EV_DETACH  2
#define EV_IN      4
#define EV_OUT     8
#define EV_EP0     16

#define IO_CHUNK   (32 * 1024)                 /* data phase chunk: 64 blocks */

/* ---------------------------------------------------------- descriptors */

static struct DeviceDescriptor g_dev = {
    .bLength = 18, .bDescriptorType = 0x01, .bcdUSB = 0x200,
    .bDeviceClass = 0, .bDeviceSubClass = 0, .bDeviceProtocol = 0,
    .bMaxPacketSize = 64, .idVendor = 0, .idProduct = 0, .bcdDevice = 0x100,
    .iManufacturer = 0, .iProduct = 0, .iSerialNumber = 0, .bNumConfigurations = 1,
};

static struct ConfigDescriptor g_conf = {
    .bLength = 9, .bDescriptorType = 2, .wTotalLength = 9 + 9 + 2 * 7,
    .bNumInterfaces = 1, .bConfigurationValue = 1, .iConfiguration = 0,
    .bmAttributes = 0xC0, .bMaxPower = 0,
};

static struct InterfaceDescriptor g_intf = {
    .bLength = 9, .bDescriptorType = 4, .bInterfaceNumber = 0,
    .bAlternateSetting = 0, .bNumEndpoints = 2,
    .bInterfaceClass = 0x08,        /* mass storage */
    .bInterfaceSubClass = 0x06,     /* SCSI transparent */
    .bInterfaceProtocol = 0x50,     /* bulk-only */
    .iInterface = 1,
};

static struct EndpointDescriptor g_ep_hi[2] = {
    { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x81, .bmAttributes = 2, .wMaxPacketSize = 512 },
    { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x02, .bmAttributes = 2, .wMaxPacketSize = 512 },
};
static struct EndpointDescriptor g_ep_full[2] = {
    { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x81, .bmAttributes = 2, .wMaxPacketSize = 64 },
    { .bLength = 7, .bDescriptorType = 5, .bEndpointAddress = 0x02, .bmAttributes = 2, .wMaxPacketSize = 64 },
};

static unsigned char g_str[] = { 0x8, 0x3, '<', 0, '>', 0, 0, 0 };

static struct UsbEndpoint g_endp[3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 } };
static struct UsbInterface g_intp = { 0xFFFFFFFF, 0, 1 };
static struct UsbData g_usbdata[2];

/* ---------------------------------------------------------------- state */

static SceUID g_ev = -1, g_lock = -1, g_thid = -1;
static volatile int g_connected;

static struct UsbdDeviceReq g_in_req, g_out_req, g_ep0_req;
static uint8_t g_cbw[512] __attribute__((aligned(64)));
static uint8_t g_csw[64] __attribute__((aligned(64)));
static uint8_t g_ep0[64] __attribute__((aligned(64)));
static uint8_t g_io[IO_CHUNK] __attribute__((aligned(64)));

static msc_state_t g_scsi;
static msc_backend_t g_be;
static int g_have_be;

static volatile uint64_t g_bytes;
static u32 g_dbg_cbws, g_dbg_errs, g_dbg_ep0;
static u8 g_dbg_last_op;
static int g_dbg_last_err;

/* ----------------------------------------------------- transfer helpers */

static int in_done(struct UsbdDeviceReq *r, int a, int b)  { (void)r; (void)a; (void)b; sceKernelSetEventFlag(g_ev, EV_IN);  return 0; }
static int out_done(struct UsbdDeviceReq *r, int a, int b) { (void)r; (void)a; (void)b; sceKernelSetEventFlag(g_ev, EV_OUT); return 0; }
static int ep0_done(struct UsbdDeviceReq *r, int a, int b) { (void)r; (void)a; (void)b; sceKernelSetEventFlag(g_ev, EV_EP0); return 0; }

/* Send `size` bytes from an aligned buffer on bulk IN. Returns 0 or < 0. */
static int bulk_in(void *data, int size)
{
    u32 res;
    sceKernelDcacheWritebackRange(data, size);
    memset(&g_in_req, 0, sizeof(g_in_req));
    g_in_req.endp = &g_endp[1];
    g_in_req.data = data;
    g_in_req.size = size;
    g_in_req.func = in_done;
    sceKernelClearEventFlag(g_ev, ~EV_IN);
    int r = sceUsbbdReqSend(&g_in_req);
    if (r < 0)
        return r;
    sceKernelWaitEventFlag(g_ev, EV_IN, PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &res, NULL);
    if (g_in_req.retcode != 0)
        return g_in_req.retcode < 0 ? g_in_req.retcode : -1;
    return 0;
}

/* Receive up to `size` bytes into an aligned buffer on bulk OUT.
 * Returns bytes received or < 0. */
static int bulk_out(void *data, int size)
{
    u32 res;
    sceKernelDcacheInvalidateRange(data, (size + 63) & ~63);
    memset(&g_out_req, 0, sizeof(g_out_req));
    g_out_req.endp = &g_endp[2];
    g_out_req.data = data;
    g_out_req.size = size;
    g_out_req.func = out_done;
    sceKernelClearEventFlag(g_ev, ~EV_OUT);
    int r = sceUsbbdReqRecv(&g_out_req);
    if (r < 0)
        return r;
    sceKernelWaitEventFlag(g_ev, EV_OUT, PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &res, NULL);
    if (g_out_req.retcode != 0)
        return g_out_req.retcode < 0 ? g_out_req.retcode : -1;
    return g_out_req.recvsize;
}

/* Fill the rest of an IN data phase with zeros (host asked for more). */
static int pad_in(uint32_t n)
{
    memset(g_io, 0, n < IO_CHUNK ? n : IO_CHUNK);
    while (n > 0) {
        uint32_t c = n < IO_CHUNK ? n : IO_CHUNK;
        int r = bulk_in(g_io, c);
        if (r < 0) return r;
        n -= c;
    }
    return 0;
}

/* Swallow an OUT data phase we don't want. */
static int drain_out(uint32_t n)
{
    while (n > 0) {
        uint32_t c = n < IO_CHUNK ? n : IO_CHUNK;
        int r = bulk_out(g_io, c);
        if (r <= 0) return r < 0 ? r : -1;
        n -= (uint32_t)r < n ? (uint32_t)r : n;
    }
    return 0;
}

/* -------------------------------------------------------- one command */

static uint32_t rd32le(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr32le(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static int handle_cbw(int len)
{
    if (len != 31 || rd32le(g_cbw) != 0x43425355)       /* "USBC" */
        return 0;                                        /* ignore garbage */

    uint32_t tag = rd32le(g_cbw + 4);
    uint32_t xfer = rd32le(g_cbw + 8);
    int dir_in = (g_cbw[12] & 0x80) != 0;
    int cdb_len = g_cbw[14] & 0x1F;
    uint8_t cdb[16];
    memcpy(cdb, g_cbw + 15, 16);
    g_dbg_cbws++;
    g_dbg_last_op = cdb[0];

    msc_result_t r;
    uint32_t done = 0;                                   /* bytes moved in the data phase */
    int err = 0;

    sceKernelWaitSema(g_lock, 1, NULL);
    msc_command(&g_scsi, cdb, cdb_len, xfer, dir_in, &r);

    if (r.data == MSC_BUF && dir_in) {
        memcpy(g_io, r.buf, r.len);
        if (r.len)
            err = bulk_in(g_io, r.len);
        done = r.len;
    } else if (r.data == MSC_READ && dir_in) {
        uint32_t lba = r.lba, left = r.count;
        uint32_t limit = xfer / MSC_BLOCK;
        if (left > limit) left = limit;
        while (left > 0 && !err) {
            uint32_t n = left < IO_CHUNK / MSC_BLOCK ? left : IO_CHUNK / MSC_BLOCK;
            int rr = (g_have_be && g_be.read) ? g_be.read(g_be.ctx, lba, g_io, n) : -1;
            if (rr < 0) {
                msc_fail(&g_scsi, &r, SK_MEDIUM_ERROR, 0x11, 0x00);   /* unrecovered read error */
                break;
            }
            err = bulk_in(g_io, n * MSC_BLOCK);
            if (!err) {
                done += n * MSC_BLOCK;
                g_bytes += n * MSC_BLOCK;
                lba += n;
                left -= n;
            }
        }
    } else if (r.data == MSC_WRITE && !dir_in) {
        uint32_t lba = r.lba, left = r.count;
        uint32_t limit = xfer / MSC_BLOCK;
        if (left > limit) left = limit;
        while (left > 0 && !err) {
            uint32_t n = left < IO_CHUNK / MSC_BLOCK ? left : IO_CHUNK / MSC_BLOCK;
            uint32_t want = n * MSC_BLOCK, got = 0;
            while (got < want && !err) {
                int rr = bulk_out(g_io + got, want - got);
                if (rr <= 0) err = rr < 0 ? rr : -1; else got += rr;
            }
            if (err)
                break;
            done += want;
            if (!g_have_be || !g_be.write || g_be.write(g_be.ctx, lba, g_io, n) < 0) {
                msc_fail(&g_scsi, &r, SK_MEDIUM_ERROR, 0x0C, 0x00);   /* write error */
                break;
            }
            lba += n;
            left -= n;
        }
    }
    sceKernelSignalSema(g_lock, 1);

    /* Finish the data phase the host expects, then send the CSW. */
    if (!err && done < xfer) {
        err = dir_in ? pad_in(xfer - done) : drain_out(xfer - done);
    }
    if (err) {
        g_dbg_errs++;
        g_dbg_last_err = err;
        return err;
    }

    wr32le(g_csw, 0x53425355);                           /* "USBS" */
    wr32le(g_csw + 4, tag);
    wr32le(g_csw + 8, xfer - (done < xfer ? done : xfer));
    g_csw[12] = r.failed ? 1 : 0;
    return bulk_in(g_csw, 13);
}

/* ---------------------------------------------------------- worker */

static int msc_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    u32 res;
    for (;;) {
        sceKernelWaitEventFlag(g_ev, EV_ATTACH, PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, &res, NULL);
        while (g_connected) {
            int n = bulk_out(g_cbw, sizeof(g_cbw));
            if (n < 0) {
                if (!g_connected)
                    break;
                sceKernelDelayThread(10 * 1000);         /* transient: retry */
                continue;
            }
            handle_cbw(n);
        }
    }
    return 0;
}

/* ---------------------------------------------------- bus callbacks */

static int cb_recvctl(int arg1, int arg2, struct DeviceRequest *req)
{
    (void)arg1; (void)arg2;
    g_dbg_ep0++;
    if (req->bmRequestType == 0xA1 && req->bRequest == 0xFE) {      /* GET MAX LUN */
        g_ep0[0] = 0;                                                /* one LUN */
        sceKernelDcacheWritebackRange(g_ep0, 64);
        memset(&g_ep0_req, 0, sizeof(g_ep0_req));
        g_ep0_req.endp = &g_endp[0];
        g_ep0_req.data = g_ep0;
        g_ep0_req.size = 1;
        g_ep0_req.func = ep0_done;
        sceUsbbdReqSend(&g_ep0_req);
    }
    /* 0x21/0xFF Bulk-Only Mass Storage Reset: nothing to reset between commands */
    return 0;
}

static int cb_func28(int a, int b, int c) { (void)a; (void)b; (void)c; return 0; }

static int cb_attach(int speed, void *a2, void *a3)
{
    (void)speed; (void)a2; (void)a3;
    g_connected = 1;
    sceKernelSetEventFlag(g_ev, EV_ATTACH);
    return 0;
}

static int cb_detach(int a1, int a2, int a3)
{
    (void)a1; (void)a2; (void)a3;
    g_connected = 0;
    sceKernelSetEventFlag(g_ev, EV_DETACH);
    return 0;
}

static void fill_usbdata(struct UsbData *u, struct EndpointDescriptor *ep)
{
    memcpy(u->devdesc, &g_dev, sizeof(g_dev));
    u->config.pconfdesc = &u->confdesc;
    u->config.pinterfaces = &u->interfaces;
    u->config.pinterdesc = &u->interdesc;
    u->config.pendp = u->endp;
    memcpy(u->confdesc.desc, &g_conf, sizeof(g_conf));
    u->confdesc.pinterfaces = &u->interfaces;
    u->interfaces.pinterdesc[0] = &u->interdesc;
    u->interfaces.intcount = 1;
    memcpy(u->interdesc.desc, &g_intf, sizeof(g_intf));
    u->interdesc.pendp = u->endp;
    memcpy(u->endp[0].desc, &ep[0], sizeof(ep[0]));
    memcpy(u->endp[1].desc, &ep[1], sizeof(ep[1]));
}

static struct UsbDriver g_driver;

static int cb_start(int size, void *p)
{
    (void)size; (void)p;
    g_connected = 0;
    memset(g_usbdata, 0, sizeof(g_usbdata));
    fill_usbdata(&g_usbdata[0], g_ep_hi);
    fill_usbdata(&g_usbdata[1], g_ep_full);
    g_driver.devp_hi = g_usbdata[0].devdesc;
    g_driver.confp_hi = &g_usbdata[0].config;
    g_driver.devp = g_usbdata[1].devdesc;
    g_driver.confp = &g_usbdata[1].config;

    if (g_thid < 0) {
        g_thid = sceKernelCreateThread("umdusb_msc", msc_thread, 0x18, 0x4000, 0, NULL);
        if (g_thid < 0)
            return -1;
        sceKernelStartThread(g_thid, 0, NULL);
    }
    return 0;
}

static int cb_stop(int size, void *p)
{
    (void)size; (void)p;
    g_connected = 0;
    sceUsbbdReqCancelAll(&g_endp[1]);
    sceUsbbdReqCancelAll(&g_endp[2]);
    sceKernelSetEventFlag(g_ev, EV_DETACH | EV_IN | EV_OUT);
    return 0;
}

static struct UsbDriver g_driver = {
    MSC_DRIVER_NAME, 3, g_endp, &g_intp,
    NULL, NULL, NULL, NULL,
    (struct StringDescriptor *)g_str,
    cb_recvctl, cb_func28, cb_attach, cb_detach,
    0, cb_start, cb_stop, NULL
};

/* --------------------------------------------------------------- API */

int msc_register(void)
{
    msc_init(&g_scsi, "SONY", "PSP UMD Bridge", "0.6");
    g_ev = sceKernelCreateEventFlag("umdusb_msc_ev", 0x200, 0, NULL);
    g_lock = sceKernelCreateSema("umdusb_msc_lock", 0, 1, 1, NULL);
    if (g_ev < 0 || g_lock < 0)
        return -1;
    return sceUsbbdRegister(&g_driver);
}

void msc_attach(const msc_backend_t *b)
{
    sceKernelWaitSema(g_lock, 1, NULL);
    if (b) {
        g_be = *b;
        g_have_be = 1;
        msc_set_medium(&g_scsi, &b->info);
    } else {
        memset(&g_be, 0, sizeof(g_be));
        g_have_be = 0;
        msc_set_medium(&g_scsi, NULL);
    }
    sceKernelSignalSema(g_lock, 1);
}

int msc_wait_removal_seen(int timeout_ms)
{
    for (int t = 0; t < timeout_ms; t += 50) {
        if (!g_connected || g_scsi.absent_reported)
            return 1;
        sceKernelDelayThread(50 * 1000);
    }
    return !g_connected || g_scsi.absent_reported;
}

int msc_wait_medium_seen(int timeout_ms)
{
    for (int t = 0; t < timeout_ms; t += 50) {
        if (!g_connected || !g_scsi.unit_attention)
            return 1;
        sceKernelDelayThread(50 * 1000);
    }
    return !g_connected || !g_scsi.unit_attention;
}

void msc_reconnect(void)
{
    sceUsbDeactivate(MSC_PID);
    sceKernelDelayThread(700 * 1000);
    sceUsbActivate(MSC_PID);
}

uint64_t msc_bytes_served(void) { return g_bytes; }
int msc_host_connected(void) { return g_connected; }

void msc_debug(char *l1, char *l2, int n)
{
    snprintf(l1, n, "msc:%s cbw:%u op:%02X ep0:%u medium:%s",
             g_connected ? "configured" : "idle", (unsigned)g_dbg_cbws, g_dbg_last_op,
             (unsigned)g_dbg_ep0, g_have_be ? (g_be.info.writable ? "rw" : "ro") : "none");
    snprintf(l2, n, "errors:%u last:%08X sense:%02X/%02X", (unsigned)g_dbg_errs,
             (unsigned)g_dbg_last_err, g_scsi.sense_key, g_scsi.asc);
}
