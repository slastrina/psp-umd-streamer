/*
 * Host preview of the status screen: compiles umdusb/ui.c against stand-ins
 * for the PSP APIs it uses and writes each screen state as a PPM image.
 *
 *   ui_preview <font.bin> <disc_dir> <out_prefix>
 *
 * disc_dir holds PSP_GAME/ICON0.PNG and PIC1.PNG (stands in for disc0:/).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <zlib.h>

typedef uint32_t u32;
typedef uint64_t u64;
typedef uint8_t u8;
typedef int SceUID;
typedef int64_t SceOff;

static u32 g_fb[512 * 272];
static u8 g_font[2048];
static int g_usb_state;
static u64 g_bytes;
static u32 g_time_us;
static char g_disc_dir[512];

/* ---- stand-ins for the PSP headers ui.c includes ---- */
#define PSP_O_RDONLY 1
#define PSP_SEEK_SET 0
#define PSP_SEEK_END 2
#define PSP_SMEM_Low 0
#define PSP_USB_CABLE_CONNECTED 0x020
#define PSP_USB_CONNECTION_ESTABLISHED 0x002
#define UI_VRAM_ADDR() (g_fb)

void pspDebugScreenInit(void) { memset(g_fb, 0, sizeof(g_fb)); }
void pspDebugScreenEnableBackColor(int e) { (void)e; }
void pspDebugScreenPrintf(const char *f, ...) { (void)f; }
void pspDebugScreenPutChar(int x, int y, u32 color, u8 ch)
{
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++)
            if (g_font[ch * 8 + r] & (0x80 >> c))
                if (x + c >= 0 && x + c < 480 && y + r >= 0 && y + r < 272)
                    g_fb[(y + r) * 512 + x + c] = color;
}
void *sceGeEdramGetAddr(void) { return g_fb; }
int sceUsbGetState(void) { return g_usb_state; }
u32 sceKernelGetSystemTimeLow(void) { return g_time_us; }

static void *g_blocks[64];
SceUID sceKernelAllocPartitionMemory(SceUID p, const char *n, int t, u32 size, void *a)
{
    (void)p; (void)n; (void)t; (void)a;
    for (int i = 0; i < 64; i++)
        if (!g_blocks[i]) { g_blocks[i] = calloc(1, size); return i; }
    return -1;
}
void *sceKernelGetBlockHeadAddr(SceUID b) { return g_blocks[b]; }
int sceKernelFreePartitionMemory(SceUID b) { free(g_blocks[b]); g_blocks[b] = NULL; return 0; }

int sceKernelDeflateDecompress(u8 *dst, u32 n, const u8 *src, u8 **end)
{
    z_stream z = {0};
    inflateInit2(&z, -15);
    z.next_in = (u8 *)src; z.avail_in = 1 << 24;
    z.next_out = dst; z.avail_out = n;
    inflate(&z, Z_FINISH);
    *end = z.next_in;
    int out = (int)(n - z.avail_out);
    inflateEnd(&z);
    return out;
}

static FILE *g_files[16];
SceUID sceIoOpen(const char *path, int flags, int mode)
{
    (void)flags; (void)mode;
    char p[1024];
    if (strncmp(path, "disc0:/", 7)) return -1;
    snprintf(p, sizeof(p), "%s/%s", g_disc_dir, path + 7);
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    for (int i = 0; i < 16; i++) if (!g_files[i]) { g_files[i] = f; return i; }
    fclose(f); return -1;
}
SceOff sceIoLseek(SceUID fd, SceOff o, int w) { fseek(g_files[fd], (long)o, w == PSP_SEEK_END ? SEEK_END : SEEK_SET); return ftell(g_files[fd]); }
int sceIoRead(SceUID fd, void *b, u32 n) { return (int)fread(b, 1, n, g_files[fd]); }
int sceIoClose(SceUID fd) { fclose(g_files[fd]); g_files[fd] = NULL; return 0; }

/* volume/bridge info */
uint64_t msc_bytes_served(void) { return g_bytes; }
static const char *g_title = "";
const char *vc_title(void) { return g_title; }
const char *vc_label(void) { return "DEMO-00001"; }
const char *vc_region(void) { return "North America"; }
uint64_t vc_iso_bytes(void) { return 943718400ull; }
int vc_extra_count(void) { return 4; }

/* pull in the real screen code (its PSP includes are skipped below) */
#define UMDUSB_HOST_PREVIEW
#include "../umdusb/ui.c"
#include "../umdusb/png_mini.c"

static void save(const char *prefix, const char *name)
{
    char p[1024];
    snprintf(p, sizeof(p), "%s%s.ppm", prefix, name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n480 272\n255\n");
    for (int y = 0; y < 272; y++)
        for (int x = 0; x < 480; x++) {
            u32 c = g_fb[y * 512 + x];
            fputc(c & 0xFF, f); fputc((c >> 8) & 0xFF, f); fputc((c >> 16) & 0xFF, f);
        }
    fclose(f);
    printf("%s\n", p);
}

static void tick_bytes(u64 add)
{
    g_bytes += add;
    g_time_us += 250000;
    ui_tick();
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: %s font.bin disc_dir out_prefix\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    fread(g_font, 1, sizeof(g_font), f);
    fclose(f);
    snprintf(g_disc_dir, sizeof(g_disc_dir), "%s", argv[2]);

    ui_init(1);
    ui_state(UI_NO_DISC, NULL);
    save(argv[3], "1_waiting");

    ui_state(UI_SPINNING, "Spinning up...");
    ui_load_art();
    save(argv[3], "2_reading");

    g_usb_state = PSP_USB_CABLE_CONNECTED | PSP_USB_CONNECTION_ESTABLISHED;
    g_title = "Demo Disc";
    ui_state(UI_READY, "Mounted on the computer as a USB drive");
    for (int i = 0; i < 12; i++) tick_bytes(350 * 1024);
    save(argv[3], "3_ready");

    ui_clear_art();
    ui_state(UI_UPDATE, "flash0 is on USB. Eject it there before leaving.");
    save(argv[3], "4_update");

    ui_state(UI_NO_DISC, "Left update mode");
    ui_state(UI_BAD, "Disc not readable (80010016). Eject to retry.");
    save(argv[3], "5_bad");
    return 0;
}
