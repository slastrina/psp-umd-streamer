/*
 * ui: status screen (see ui.h).
 *
 * Rendering model: a 480x272 backdrop (dimmed PIC1 or a gradient, with the
 * panels and icon baked in) lives in user memory, which is free because the
 * XMB never starts. Text and live widgets are drawn over it; before
 * redrawing an element its rectangle is restored from the backdrop, so text
 * can sit on artwork without boxes and nothing flickers.
 */
#ifndef UMDUSB_NO_DISPLAY

#include <string.h>
#include <stdio.h>

#ifndef UMDUSB_HOST_PREVIEW          /* test/ui_preview.c provides stand-ins */
#include <pspkernel.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspusb.h>
#include <pspsysmem.h>
#include <psputilsforkernel.h>
#include "psp_msc.h"
#include "vfat_core.h"
#endif

#include "ui.h"
#include "png_mini.h"

/* Framebuffer address; overridable so test/ui_preview.c can render on the host. */
#ifndef UI_VRAM_ADDR
#define UI_VRAM_ADDR() ((u32 *)(0x40000000 | (u32)sceGeEdramGetAddr()))
#endif

#define SCR_W   480
#define SCR_H   272
#define STRIDE  512
/* Set by the build (git tag in CI, `git describe` locally). */
#ifndef UMDUSB_VERSION
#define UMDUSB_VERSION "dev"
#endif
#define VERSION UMDUSB_VERSION

/* Colours are 0xAABBGGRR (PSP 8888). */
#define RGB(r, g, b)  (0xFF000000u | ((u32)(b) << 16) | ((u32)(g) << 8) | (u32)(r))
#define C_WHITE   RGB(255, 255, 255)
#define C_TEXT    RGB(230, 232, 238)
#define C_DIM     RGB(150, 156, 170)
#define C_GREEN   RGB(92, 214, 120)
#define C_AMBER   RGB(255, 176, 48)
#define C_RED     RGB(255, 96, 96)
#define C_BLUE    RGB(96, 168, 255)
#define C_BLACK   RGB(0, 0, 0)

/* Layout */
#define BAR_H     18
#define HINT_Y    254
#define ICON_X    24
#define ICON_Y    36
#define ICON_W    144
#define ICON_H    80
#define INFO_X    184
#define PANEL_X   16
#define PANEL_Y   134
#define PANEL_W   448
#define PANEL_H   80
#define METER_X   28
#define METER_Y   200
#define METER_W   424

static u32 *g_vram;
static u32 *g_bg;
static SceUID g_bg_blk = -1;
static int g_plugin;

/* artwork (decoded RGBA, user memory) */
static SceUID g_pic_blk = -1, g_icon_blk = -1;
static u8 *g_pic, *g_icon;
static u32 g_pic_w, g_pic_h, g_icon_w, g_icon_h;
static int g_have_disc_info;

static enum ui_state g_state = UI_STARTING;
static int g_flash = 0;         /* partition shown in update mode */
static char g_detail[64];

/* live widgets */
static u64 g_last_bytes;
static u32 g_last_us;
static u32 g_rate;              /* bytes/s, smoothed */
static char g_last_usb[32], g_last_tp[48];
static int g_last_meter = -1;

/* --------------------------------------------------------- memory/io */

static void *ualloc(SceUID *blk, u32 size, const char *name)
{
    *blk = sceKernelAllocPartitionMemory(2, name, PSP_SMEM_Low, size, NULL);
    return *blk >= 0 ? sceKernelGetBlockHeadAddr(*blk) : NULL;
}

static void ufree(SceUID *blk)
{
    if (*blk >= 0)
        sceKernelFreePartitionMemory(*blk);
    *blk = -1;
}

static int k_inflate(uint8_t *dst, uint32_t n, const uint8_t *src, uint32_t sn)
{
    (void)sn;
    u8 *end;
    return sceKernelDeflateDecompress(dst, n, src, &end);
}

/* Read a PNG from the disc and decode it into user memory. */
static u8 *load_png(const char *path, SceUID *out_blk, u32 *w, u32 *h)
{
    u8 *img = NULL;
    SceUID fblk = -1, sblk = -1;
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
    if (fd < 0)
        return NULL;
    int len = (int)sceIoLseek(fd, 0, PSP_SEEK_END);
    sceIoLseek(fd, 0, PSP_SEEK_SET);
    u8 *file = (len > 0 && len < 2 * 1024 * 1024) ? ualloc(&fblk, len, "ui_png") : NULL;
    if (file && sceIoRead(fd, file, len) == len && png_info(file, len, w, h) == 0) {
        u32 ss = png_scratch_size(file, len);
        u8 *scratch = ualloc(&sblk, ss, "ui_scr");
        img = scratch ? ualloc(out_blk, *w * *h * 4, "ui_img") : NULL;
        if (img && png_decode(file, len, img, scratch, k_inflate) < 0) {
            ufree(out_blk);
            img = NULL;
        }
    }
    sceIoClose(fd);
    ufree(&sblk);
    ufree(&fblk);
    return img;
}

/* ------------------------------------------------------------ drawing */

static inline u32 shade(u32 c, int num, int den)
{
    u32 r = (c & 0xFF) * num / den, g = ((c >> 8) & 0xFF) * num / den, b = ((c >> 16) & 0xFF) * num / den;
    return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static void bg_darken(int x, int y, int w, int h, int num, int den)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            g_bg[j * SCR_W + i] = shade(g_bg[j * SCR_W + i], num, den);
}

static void bg_fill(int x, int y, int w, int h, u32 c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            g_bg[j * SCR_W + i] = c;
}

static void bg_frame(int x, int y, int w, int h, u32 c)
{
    bg_fill(x, y, w, 1, c);
    bg_fill(x, y + h - 1, w, 1, c);
    bg_fill(x, y, 1, h, c);
    bg_fill(x + w - 1, y, 1, h, c);
}

/* Composite an RGBA image onto the backdrop, nearest-neighbour scaled. */
static void bg_image(const u8 *img, u32 iw, u32 ih, int x, int y, int w, int h, int num, int den)
{
    for (int j = 0; j < h; j++) {
        const u8 *row = img + (j * ih / h) * iw * 4;
        for (int i = 0; i < w; i++) {
            const u8 *p = row + (i * iw / w) * 4;
            u32 a = p[3];
            u32 *d = &g_bg[(y + j) * SCR_W + x + i];
            u32 dr = *d & 0xFF, dg = (*d >> 8) & 0xFF, db = (*d >> 16) & 0xFF;
            u32 r = (p[0] * num / den * a + dr * (255 - a)) / 255;
            u32 g = (p[1] * num / den * a + dg * (255 - a)) / 255;
            u32 b = (p[2] * num / den * a + db * (255 - a)) / 255;
            *d = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
    }
}

/* Simple UMD illustration for the empty icon slot. */
static void bg_disc(int cx, int cy, int r)
{
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++) {
            int d2 = x * x + y * y;
            u32 *p = &g_bg[(cy + y) * SCR_W + cx + x];
            if (d2 <= r * r && d2 >= (r - 2) * (r - 2))
                *p = RGB(120, 128, 146);
            else if (d2 <= (r / 3) * (r / 3) && d2 >= (r / 3 - 2) * (r / 3 - 2))
                *p = RGB(120, 128, 146);
            else if (d2 < (r - 2) * (r - 2) && d2 > (r / 3) * (r / 3))
                *p = shade(*p, 13, 10);
        }
}

/* Flash chip illustration for update mode. */
static void bg_chip(int cx, int cy)
{
    int w = 56, h = 40, x = cx - w / 2, y = cy - h / 2;
    for (int i = 0; i < 6; i++) {                       /* pins */
        int px = x + 6 + i * 9;
        bg_fill(px, y - 7, 4, 7, RGB(150, 120, 70));
        bg_fill(px, y + h, 4, 7, RGB(150, 120, 70));
    }
    bg_fill(x, y, w, h, RGB(36, 32, 30));
    bg_frame(x, y, w, h, C_AMBER);
    bg_fill(x + 5, y + 5, 5, 5, C_AMBER);               /* pin-1 dot */
}

static void restore(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCR_W) w = SCR_W - x;
    if (y + h > SCR_H) h = SCR_H - y;
    for (int j = y; j < y + h; j++)
        memcpy(&g_vram[j * STRIDE + x], &g_bg[j * SCR_W + x], w * 4);
}

static void vfill(int x, int y, int w, int h, u32 c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            g_vram[j * STRIDE + i] = c;
}

/* Text with a drop shadow; clears `clear_w` pixels of backdrop first. */
static void text(int x, int y, u32 color, const char *s, int clear_w)
{
    if (clear_w)
        restore(x, y, clear_w, 9);
    for (int i = 0; s[i] && x + i * 8 < SCR_W - 7; i++) {
        unsigned char c = (unsigned char)s[i] < 0x80 ? s[i] : '?';
        pspDebugScreenPutChar(x + i * 8 + 1, y + 1, C_BLACK, c);
        pspDebugScreenPutChar(x + i * 8, y, color, c);
    }
}

static void text_right(int xr, int y, u32 color, const char *s, int clear_w)
{
    if (clear_w)
        restore(xr - clear_w, y, clear_w, 9);
    text(xr - (int)strlen(s) * 8, y, color, s, 0);
}

static int is_ascii(const char *s)
{
    for (; *s; s++)
        if ((unsigned char)*s >= 0x80) return 0;
    return 1;
}

/* ---------------------------------------------------------- composition */

static u32 accent(void) { return g_state == UI_UPDATE ? C_AMBER : C_BLUE; }

static void build_backdrop(void)
{
    /* base: dimmed PIC1, or a dark gradient */
    if (g_pic) {
        bg_fill(0, 0, SCR_W, SCR_H, C_BLACK);
        bg_image(g_pic, g_pic_w, g_pic_h, 0, 0, SCR_W, SCR_H, 1, 3);
    } else {
        int warm = g_state == UI_UPDATE;
        for (int y = 0; y < SCR_H; y++) {
            u32 c = warm ? RGB(34 - y / 16, 24 - y / 20, 14 - y / 30)
                         : RGB(18 - y / 24, 22 - y / 20, 36 - y / 12);
            bg_fill(0, y, SCR_W, 1, c);
        }
    }

    /* status bar, hint bar, state panel */
    bg_darken(0, 0, SCR_W, BAR_H, 2, 5);
    bg_fill(0, BAR_H, SCR_W, 1, shade(accent(), 3, 5));
    bg_darken(0, HINT_Y - 1, SCR_W, SCR_H - HINT_Y + 1, 2, 5);
    bg_fill(0, HINT_Y - 1, SCR_W, 1, RGB(60, 64, 76));
    bg_darken(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 1, 2);
    bg_frame(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, RGB(70, 76, 92));

    /* info panel behind the text, so it reads over busy artwork */
    bg_darken(INFO_X - 8, ICON_Y - 1, SCR_W - INFO_X - 8, ICON_H + 2, 2, 5);

    /* icon slot */
    bg_darken(ICON_X - 1, ICON_Y - 1, ICON_W + 2, ICON_H + 2, 1, 2);
    if (g_icon)
        bg_image(g_icon, g_icon_w, g_icon_h, ICON_X, ICON_Y, ICON_W, ICON_H, 1, 1);
    else if (g_state == UI_UPDATE)
        bg_chip(ICON_X + ICON_W / 2, ICON_Y + ICON_H / 2);
    else
        bg_disc(ICON_X + ICON_W / 2, ICON_Y + ICON_H / 2, 34);
    bg_frame(ICON_X - 1, ICON_Y - 1, ICON_W + 2, ICON_H + 2,
             g_state == UI_UPDATE ? shade(C_AMBER, 3, 5) : RGB(110, 118, 136));

    /* meter track */
    bg_fill(METER_X, METER_Y, METER_W, 4, RGB(40, 44, 54));
}

static void draw_info(void)
{
    char line[64];
    if (g_state == UI_UPDATE) {
        static const char *what[4] = {
            "firmware, ARK, umdusb, PLUGINS",
            "settings & registry - careful",
            "licences / activation data",
            "spare partition",
        };
        char l[48];
        if (g_flash < 0)
            snprintf(l, sizeof(l), "Update mode: Memory Stick");
        else
            snprintf(l, sizeof(l), "Update mode: flash%d", g_flash);
        text(INFO_X, ICON_Y + 6, C_AMBER, l, 0);
        text(INFO_X, ICON_Y + 22, C_TEXT, g_flash < 0 ? "ms0: as the PSP sees it" : what[g_flash & 3], 0);
        text(INFO_X, ICON_Y + 36, C_DIM, "Read-write on the computer.", 0);
        text(INFO_X, ICON_Y + 48, C_DIM, "Eject there before pressing", 0);
        text(INFO_X, ICON_Y + 60, C_DIM, "HOME. Power cycle after changes.", 0);
        return;
    }
    if (!g_have_disc_info) {
        text(INFO_X, ICON_Y + 6, C_TEXT, g_state == UI_SPINNING ? "Reading disc..." : "No disc", 0);
        text(INFO_X, ICON_Y + 22, C_DIM, "Insert a UMD to share it over USB", 0);
        return;
    }
    const char *title = vc_title();
    int show_title = title[0] && is_ascii(title);
    text(INFO_X, ICON_Y + 6, C_WHITE, show_title ? title : vc_label(), 0);
    if (show_title)
        snprintf(line, sizeof(line), "%s%s%s", vc_label(), vc_region() ? "  -  " : "", vc_region() ? vc_region() : "");
    else
        snprintf(line, sizeof(line), "%s", vc_region() ? vc_region() : "");
    text(INFO_X, ICON_Y + 22, C_TEXT, line, 0);
    snprintf(line, sizeof(line), "%u MB disc image", (unsigned)(vc_iso_bytes() / (1024 * 1024)));
    text(INFO_X, ICON_Y + 36, C_DIM, line, 0);
    snprintf(line, sizeof(line), "%d files in EXTRAS/", vc_extra_count());
    text(INFO_X, ICON_Y + 48, C_DIM, line, 0);
    if (title[0] && !is_ascii(title))
        text(INFO_X, ICON_Y + 60, C_DIM, "Full title in metadata.json", 0);
}

static void draw_state(void)
{
    static const struct { const char *label; u32 color; } k[] = {
        [UI_STARTING] = { "STARTING",            C_TEXT },
        [UI_NO_DISC]  = { "WAITING FOR DISC",    C_TEXT },
        [UI_SPINNING] = { "READING DISC",        C_BLUE },
        [UI_READY]    = { "READY - ON USB",      C_GREEN },
        [UI_BAD]      = { "DISC PROBLEM",        C_RED },
        [UI_UPDATE]   = { "UPDATE MODE",         C_AMBER },
        [UI_FATAL]    = { "ERROR",               C_RED },
    };
    restore(PANEL_X + 2, PANEL_Y + 2, PANEL_W - 4, 46);
    /* state dot */
    vfill(PANEL_X + 12, PANEL_Y + 13, 6, 6, k[g_state].color);
    text(PANEL_X + 26, PANEL_Y + 12, k[g_state].color, k[g_state].label, 0);
    if (g_detail[0])
        text(PANEL_X + 26, PANEL_Y + 28, C_DIM, g_detail, 0);
}

static void draw_hints(void)
{
    restore(0, HINT_Y, SCR_W, SCR_H - HINT_Y);
    if (g_plugin)
        text(8, HINT_Y + 5, C_DIM, g_state == UI_UPDATE ? "HOME: next flash / bridge   SELECT: info"
                                                        : "HOME: update   SELECT: info   L at boot: XMB", 0);
    else
        text(8, HINT_Y + 5, C_DIM, "Hold TRIANGLE: install   START+SELECT: exit", 0);
    text_right(SCR_W - 8, HINT_Y + 5, RGB(100, 106, 120), VERSION, 0);
}

static void draw_mode_pill(void)
{
    const char *label = g_state == UI_UPDATE ? "UPDATE" : "BRIDGE";
    u32 c = g_state == UI_UPDATE ? C_AMBER : (g_state == UI_READY ? C_GREEN : C_BLUE);
    restore(0, 0, 200, BAR_H);
    int w = (int)strlen(label) * 8 + 12;
    vfill(6, 3, w, 12, c);
    for (int i = 0; label[i]; i++)
        pspDebugScreenPutChar(12 + i * 8, 5, C_BLACK, label[i]);
    text(6 + w + 10, 5, C_DIM, "UMD > USB", 0);
}

static void draw_debug(void);

static void redraw_all(void)
{
    build_backdrop();
    restore(0, 0, SCR_W, SCR_H);
    draw_mode_pill();
    draw_info();
    draw_state();
    draw_hints();
    draw_debug();
    g_last_usb[0] = g_last_tp[0] = 0;
    g_last_meter = -1;
    ui_tick();
}

/* --------------------------------------------------------------- API */

void ui_init(int plugin_mode)
{
    g_plugin = plugin_mode;
    pspDebugScreenInit();
    pspDebugScreenEnableBackColor(0);
    g_vram = UI_VRAM_ADDR();
    g_bg = ualloc(&g_bg_blk, SCR_W * SCR_H * 4, "ui_bg");
    if (!g_bg) {
        /* No memory for the backdrop: fall back to the plain console. */
        pspDebugScreenEnableBackColor(1);
        pspDebugScreenPrintf("UMD-USB bridge " VERSION "\n");
        return;
    }
    g_last_us = sceKernelGetSystemTimeLow();
    redraw_all();
}

void ui_state(enum ui_state st, const char *detail)
{
    int theme_change = (st == UI_UPDATE) != (g_state == UI_UPDATE);
    g_state = st;
    if (st == UI_READY)
        g_have_disc_info = 1;     /* vc_* now describe this disc */
    g_detail[0] = 0;
    if (detail)
        strncpy(g_detail, detail, sizeof(g_detail) - 1);
    if (!g_bg) {
        pspDebugScreenPrintf("[%d] %s\n", st, detail ? detail : "");
        return;
    }
    if (theme_change) {
        redraw_all();
        return;
    }
    draw_mode_pill();
    restore(INFO_X, ICON_Y, SCR_W - INFO_X - 8, ICON_H);
    draw_info();
    draw_state();
    draw_hints();
}

void ui_load_art(void)
{
    if (!g_bg)
        return;
    ui_clear_art();
    static const char *dirs[] = { "disc0:/PSP_GAME/", "disc0:/UMD_VIDEO/" };
    char path[64];
    for (int i = 0; i < 2 && !g_icon; i++) {
        snprintf(path, sizeof(path), "%sICON0.PNG", dirs[i]);
        g_icon = load_png(path, &g_icon_blk, &g_icon_w, &g_icon_h);
        snprintf(path, sizeof(path), "%sPIC1.PNG", dirs[i]);
        if (!g_pic)
            g_pic = load_png(path, &g_pic_blk, &g_pic_w, &g_pic_h);
    }
    redraw_all();
}

void ui_clear_art(void)
{
    ufree(&g_icon_blk);
    ufree(&g_pic_blk);
    g_icon = g_pic = NULL;
    if (g_have_disc_info) {
        g_have_disc_info = 0;
        if (g_bg)
            redraw_all();
    }
}

static char g_dbg1[96], g_dbg2[96];
static int g_dbg_visible;       /* toggled with SELECT */

#define DBG_Y (PANEL_Y + PANEL_H + 6)

static void draw_debug(void)
{
    if (!g_dbg_visible)
        return;
    text(8, DBG_Y, RGB(120, 126, 142), g_dbg1, SCR_W - 16);
    text(8, DBG_Y + 12, RGB(120, 126, 142), g_dbg2, SCR_W - 16);
}

void ui_note(const char *detail)
{
    g_detail[0] = 0;
    if (detail)
        strncpy(g_detail, detail, sizeof(g_detail) - 1);
    if (g_bg)
        draw_state();
}

void ui_set_flash(int part)
{
    g_flash = part;
}

void ui_toggle_debug(void)
{
    if (!g_bg)
        return;
    g_dbg_visible = !g_dbg_visible;
    if (g_dbg_visible)
        draw_debug();
    else
        restore(0, DBG_Y, SCR_W, 22);
}

void ui_debug(const char *l1, const char *l2)
{
    if (!g_bg || (!strcmp(g_dbg1, l1) && !strcmp(g_dbg2, l2)))
        return;
    strncpy(g_dbg1, l1, sizeof(g_dbg1) - 1);
    strncpy(g_dbg2, l2, sizeof(g_dbg2) - 1);
    draw_debug();
}

void ui_tick(void)
{
    if (!g_bg)
        return;

    /* throughput, smoothed */
    u32 now = sceKernelGetSystemTimeLow();
    u64 bytes = msc_bytes_served();
    u32 dt = now - g_last_us;
    if (dt >= 200000) {
        u32 inst = (u32)((bytes - g_last_bytes) * 1000000ull / dt);
        g_rate = (g_rate * 2 + inst) / 3;
        g_last_bytes = bytes;
        g_last_us = now;
    }

    /* USB state, right of the status bar */
    char usb[32];
    u32 uc;
    int u = sceUsbGetState();
    if (g_state != UI_READY && g_state != UI_UPDATE) {
        strcpy(usb, "USB: idle"); uc = C_DIM;
    } else if (u & PSP_USB_CONNECTION_ESTABLISHED) {
        strcpy(usb, "USB: connected"); uc = C_GREEN;
    } else if (u & PSP_USB_CABLE_CONNECTED) {
        strcpy(usb, "USB: cable in"); uc = C_AMBER;
    } else {
        strcpy(usb, "USB: no cable"); uc = C_DIM;
    }
    if (strcmp(usb, g_last_usb)) {
        text_right(SCR_W - 8, 5, uc, usb, 160);
        strcpy(g_last_usb, usb);
    }

    /* served + rate */
    char tp[48];
    if (g_state == UI_READY) {
        u32 mb10 = (u32)(bytes * 10 / (1024 * 1024));
        u32 r100 = (u32)((u64)g_rate * 100 / (1024 * 1024));
        snprintf(tp, sizeof(tp), "Served %u.%u MB    %u.%02u MB/s",
                 (unsigned)(mb10 / 10), (unsigned)(mb10 % 10), (unsigned)(r100 / 100), (unsigned)(r100 % 100));
    } else {
        tp[0] = 0;
    }
    if (strcmp(tp, g_last_tp)) {
        restore(PANEL_X + 26, PANEL_Y + 48, PANEL_W - 40, 10);
        if (tp[0])
            text(PANEL_X + 26, PANEL_Y + 48, C_TEXT, tp, 0);
        strcpy(g_last_tp, tp);
    }

    /* activity meter: UMD peaks around 1.4 MB/s */
    int fill = g_state == UI_READY ? (int)((u64)g_rate * METER_W / (1400 * 1024)) : 0;
    if (fill > METER_W) fill = METER_W;
    if (fill != g_last_meter) {
        restore(METER_X, METER_Y, METER_W, 4);
        if (fill > 0)
            vfill(METER_X, METER_Y, fill, 4, C_GREEN);
        g_last_meter = fill;
    }
}

#endif /* UMDUSB_NO_DISPLAY */
