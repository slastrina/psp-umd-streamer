/*
 * vfat_core: virtual read-only FAT16 volume over a UMD. See vfat_core.h.
 *
 * Geometry is PRO CFW usbdevice's, known to work with the PSP's usbstor and
 * with Windows/macOS hosts:
 *   512-byte sectors, 64 sectors (32 KiB) per cluster, 8 reserved sectors,
 *   2 FATs x 244 sectors, 512 root entries, 0x3CF800 sectors (~1.9 GiB).
 */

#include "vfat_core.h"
#include <string.h>
#include <stdio.h>

/* ------------------------------------------------------------- geometry */

#define TOTAL_SECTORS   0x3CF800u
#define RESERVED        8u
#define FAT_SECTORS     244u
#define FAT1_SEC        RESERVED
#define FAT2_SEC        (RESERVED + FAT_SECTORS)
#define ROOT_SEC        (RESERVED + 2 * FAT_SECTORS)          /* 0x1F0 */
#define ROOT_ENTRIES    512u
#define ROOT_SECTORS    (ROOT_ENTRIES * 32 / VC_SECTOR)        /* 32 */
#define DATA_SEC        (ROOT_SEC + ROOT_SECTORS)              /* 0x210 */
#define SPC             64u
#define CLUSTER_BYTES   (SPC * VC_SECTOR)
#define LAST_CLUSTER    (2 + (TOTAL_SECTORS - DATA_SEC) / SPC - 1)

#define ATTR_RO   0x01
#define ATTR_HID  0x02
#define ATTR_VOL  0x08
#define ATTR_DIR  0x10
#define ATTR_ARC  0x20
#define ATTR_LFN  0x0F

/* ---------------------------------------------------------------- state */

enum { K_UMD, K_RAM };

typedef struct {
    char        name[13];     /* display name, e.g. "ICON0.PNG" */
    uint8_t     kind;
    uint32_t    cl0, ncl;     /* first cluster, cluster count */
    uint32_t    size;         /* bytes served */
    uint32_t    lba;          /* K_UMD: first UMD sector */
    const uint8_t *ram;       /* K_RAM: backing buffer (after `pre`) */
    const uint8_t *pre;       /* K_RAM: optional header served first */
    uint32_t    pre_len;
} vfile_t;

#define MAX_FILES 16

static vfile_t  g_files[MAX_FILES];
static int      g_nfiles;
static int      g_nextras;

static uint8_t  g_boot[VC_SECTOR];
static uint8_t  g_root[ROOT_SECTORS * VC_SECTOR];
static uint8_t  g_extras_dir[1024];
static char     g_meta[8192];
static uint32_t g_meta_len;
static char     g_label[12];
static char     g_title[128];
static const char *g_region;
static uint64_t g_iso_bytes;

static uint16_t g_fdate, g_ftime;

static uint8_t  g_sec[UMD_SECTOR] __attribute__((aligned(64)));   /* scratch */
static uint8_t  g_cache[UMD_SECTOR] __attribute__((aligned(64)));
static int64_t  g_cache_lba = -1;

static uint8_t  g_sfo[16384] __attribute__((aligned(64)));

/* Volume icon: ICON0.PNG held once in RAM, served behind small headers as
 * .VolumeIcon.icns (macOS) and GAME.ICO (Windows). Both formats can embed a
 * PNG as-is; Finder keeps the 144x80 aspect ratio. */
static uint8_t  g_icon[65536] __attribute__((aligned(64)));
static uint32_t g_icon_len;
static uint8_t  g_icns_hdr[16];
static uint8_t  g_ico_hdr[22];
static uint8_t  g_appledouble[4096];
static uint8_t  g_autorun[768];
static uint32_t g_autorun_len;
static uint32_t g_sfo_len;

/* ------------------------------------------------------------- helpers */

static void le16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static void le32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint16_t rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static int is_digit(char c) { return c >= '0' && c <= '9'; }
static int upper(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }

static uint32_t num(const char *s, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; i++)
        v = v * 10 + (s[i] - '0');
    return v;
}

/* Copy a space-padded ISO9660 string field, trimmed, printable ASCII only. */
static void iso_str(char *dst, const uint8_t *src, int n)
{
    int end = n;
    while (end > 0 && (src[end - 1] == ' ' || src[end - 1] == 0))
        end--;
    for (int i = 0; i < end; i++)
        dst[i] = (src[i] >= 0x20 && src[i] < 0x7F) ? src[i] : '?';
    dst[end] = 0;
}

/* ------------------------------------------------------------ JSON out */

static void j_raw(const char *s)
{
    while (*s && g_meta_len < sizeof(g_meta) - 1)
        g_meta[g_meta_len++] = *s++;
    g_meta[g_meta_len] = 0;
}

/* Escaped JSON string of at most n bytes (stops at NUL). */
static void j_strn(const char *s, int n)
{
    char tmp[8];
    j_raw("\"");
    for (int i = 0; i < n && s[i]; i++) {
        unsigned char c = s[i];
        if (c == '"' || c == '\\') {
            tmp[0] = '\\'; tmp[1] = c; tmp[2] = 0;
        } else if (c < 0x20) {
            snprintf(tmp, sizeof(tmp), "\\u%04x", c);
        } else {
            tmp[0] = c; tmp[1] = 0;
        }
        j_raw(tmp);
    }
    j_raw("\"");
}

static void j_str(const char *s) { j_strn(s, 0x7FFFFFFF); }

static void j_key(int *first, const char *indent, const char *k)
{
    j_raw(*first ? "\n" : ",\n");
    *first = 0;
    j_raw(indent);
    j_str(k);
    j_raw(": ");
}

static void j_u32(uint32_t v)
{
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%u", (unsigned)v);
    j_raw(tmp);
}

static void j_u64(uint64_t v)
{
    char tmp[24];
    int i = sizeof(tmp) - 1;
    tmp[i] = 0;
    do { tmp[--i] = '0' + (v % 10); v /= 10; } while (v);
    j_raw(&tmp[i]);
}

/* Append ASCII/UTF-8 `s` to `buf` as UTF-16LE. Returns new length. */
static uint32_t put_utf16(uint8_t *buf, uint32_t len, uint32_t cap, const char *s)
{
    const unsigned char *u = (const unsigned char *)s;
    while (*u && len + 4 <= cap) {
        uint32_t cp;
        if (u[0] < 0x80) {
            cp = *u++;
        } else if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) {
            cp = ((u[0] & 0x1F) << 6) | (u[1] & 0x3F);
            u += 2;
        } else if ((u[0] & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) {
            cp = ((u[0] & 0x0F) << 12) | ((u[1] & 0x3F) << 6) | (u[2] & 0x3F);
            u += 3;
        } else {
            cp = '?';                       /* 4-byte or malformed: replace */
            u++;
            while ((*u & 0xC0) == 0x80) u++;
        }
        if (cp < 0x20 && cp != '\r' && cp != '\n')
            cp = ' ';
        buf[len++] = cp & 0xFF;
        buf[len++] = cp >> 8;
    }
    return len;
}

/* ------------------------------------------------------- ISO9660 parse */

typedef struct { uint32_t lba, size; int is_dir; } isoent_t;

/* Find `name` (case-insensitive, ";1" version suffix ignored) in a directory. */
static int iso_find(vc_read_fn rd, void *ctx, uint32_t dir_lba, uint32_t dir_size,
                    const char *name, isoent_t *out)
{
    uint32_t nsec = (dir_size + UMD_SECTOR - 1) / UMD_SECTOR;
    size_t nlen = strlen(name);
    if (nsec > 32)
        nsec = 32;

    for (uint32_t s = 0; s < nsec; s++) {
        if (rd(ctx, dir_lba + s, g_sec, 1) < 0)
            return -1;
        uint32_t off = 0;
        while (off < UMD_SECTOR) {
            const uint8_t *r = g_sec + off;
            uint8_t len = r[0];
            if (len == 0)
                break;                       /* rest of sector is padding */
            if (len < 34 || off + len > UMD_SECTOR)
                break;
            uint8_t fl = r[32];
            const char *fn = (const char *)r + 33;
            size_t cmp = fl;
            for (size_t i = 0; i < fl; i++)
                if (fn[i] == ';') { cmp = i; break; }
            if (cmp == nlen) {
                size_t i = 0;
                while (i < nlen && upper(fn[i]) == upper(name[i]))
                    i++;
                if (i == nlen) {
                    out->lba = rd32(r + 2);
                    out->size = rd32(r + 10);
                    out->is_dir = (r[25] & 2) != 0;
                    return 0;
                }
            }
            off += len;
        }
    }
    return -1;
}

static int read_small_file(vc_read_fn rd, void *ctx, const isoent_t *e, uint8_t *buf, uint32_t cap)
{
    if (e->size > cap)
        return -1;
    uint32_t nsec = (e->size + UMD_SECTOR - 1) / UMD_SECTOR;
    for (uint32_t i = 0; i < nsec; i++) {
        if (rd(ctx, e->lba + i, g_sec, 1) < 0)
            return -1;
        uint32_t n = e->size - i * UMD_SECTOR;
        if (n > UMD_SECTOR)
            n = UMD_SECTOR;
        memcpy(buf + i * UMD_SECTOR, g_sec, n);
    }
    return (int)e->size;
}

/* -------------------------------------------------------- directories */

static void put_entry(uint8_t *e, const char sfn[11], uint8_t attr, uint32_t cluster, uint32_t size)
{
    memset(e, 0, 32);
    memcpy(e, sfn, 11);
    e[11] = attr;
    le16(e + 14, g_ftime);  le16(e + 16, g_fdate);   /* created */
    le16(e + 18, g_fdate);                          /* accessed */
    le16(e + 22, g_ftime);  le16(e + 24, g_fdate);   /* modified */
    le16(e + 26, (uint16_t)cluster);
    le32(e + 28, size);
}

/* "ICON0.PNG" -> "ICON0   PNG". Returns 0 if the name is a valid upper-case 8.3 name. */
static int make_sfn(const char *name, char sfn[11])
{
    memset(sfn, ' ', 11);
    const char *dot = strchr(name, '.');
    size_t base = dot ? (size_t)(dot - name) : strlen(name);
    size_t ext = dot ? strlen(dot + 1) : 0;
    if (base == 0 || base > 8 || ext > 3)
        return -1;
    for (size_t i = 0; i < base; i++) {
        if (name[i] >= 'a' && name[i] <= 'z') return -1;
        sfn[i] = name[i];
    }
    for (size_t i = 0; i < ext; i++) {
        if (dot[1 + i] >= 'a' && dot[1 + i] <= 'z') return -1;
        sfn[8 + i] = dot[1 + i];
    }
    return 0;
}

static uint8_t lfn_checksum(const char sfn[11])
{
    uint8_t sum = 0;
    for (int i = 0; i < 11; i++)
        sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + (uint8_t)sfn[i]);
    return sum;
}

/* Write VFAT long-name entries for ASCII `lfn`. Returns entries written. */
static int put_lfn(uint8_t *dst, const char *lfn, const char sfn[11])
{
    static const uint8_t pos[13] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    int len = (int)strlen(lfn);
    int n = (len + 12) / 13;
    uint8_t ck = lfn_checksum(sfn);

    for (int k = n; k >= 1; k--) {
        uint8_t *e = dst + (n - k) * 32;
        memset(e, 0, 32);
        e[0] = (uint8_t)(k | (k == n ? 0x40 : 0));
        e[11] = ATTR_LFN;
        e[13] = ck;
        for (int j = 0; j < 13; j++) {
            int c = (k - 1) * 13 + j;
            uint16_t ch = c < len ? (uint8_t)lfn[c] : (c == len ? 0x0000 : 0xFFFF);
            /* FAT forbids a trailing '.'; macOS stores it as U+F029 (the
             * Services-for-Macintosh mapping), e.g. the root's "._." */
            if (c == len - 1 && lfn[c] == '.')
                ch = 0xF029;
            le16(e + pos[j], ch);
        }
    }
    return n;
}

/* ---------------------------------------------------------- allocation */

static uint32_t g_next_cl;

static vfile_t *add_file(const char *name, uint8_t kind, uint32_t size, uint32_t lba, const uint8_t *ram)
{
    if (g_nfiles >= MAX_FILES)
        return NULL;
    uint32_t ncl = size ? (size + CLUSTER_BYTES - 1) / CLUSTER_BYTES : 1;
    if (g_next_cl + ncl - 1 > LAST_CLUSTER)
        return NULL;                           /* doesn't fit on the volume */
    vfile_t *f = &g_files[g_nfiles++];
    memset(f, 0, sizeof(*f));
    strncpy(f->name, name, sizeof(f->name) - 1);
    f->kind = kind;
    f->cl0 = g_next_cl;
    f->ncl = ncl;
    f->size = size;
    f->lba = lba;
    f->ram = ram;
    g_next_cl += ncl;
    return f;
}

static const vfile_t *find_cluster(uint32_t c)
{
    for (int i = 0; i < g_nfiles; i++)
        if (c >= g_files[i].cl0 && c < g_files[i].cl0 + g_files[i].ncl)
            return &g_files[i];
    return NULL;
}

/* ------------------------------------------------------------ metadata */

static const char *region_of(const char *id)
{
    /* Third letter of the product code: ULJS, ULUS, ULES, ULAS, ULKS... */
    if (strlen(id) < 4)
        return NULL;
    switch (id[2]) {
    case 'J': return "Japan";
    case 'U': return "North America";
    case 'E': return "Europe";
    case 'A': return "Asia";
    case 'K': return "Korea";
    default:  return NULL;
    }
}

static const char *umd_type_str(uint32_t t)
{
    if (t & VC_UMD_GAME)  return "game";
    if (t & VC_UMD_VIDEO) return "video";
    if (t & VC_UMD_AUDIO) return "audio";
    return "unknown";
}

/* Emit PARAM.SFO as a JSON object. Fills title/disc_id if found. */
static void emit_sfo(const char *indent, char *title, int title_cap, char *disc_id, int id_cap)
{
    const uint8_t *s = g_sfo;
    int first = 1;
    j_raw("{");
    if (g_sfo_len < 20 || memcmp(s, "\0PSF", 4) != 0) {
        j_raw("}");
        return;
    }
    uint32_t koff = rd32(s + 8), doff = rd32(s + 12), cnt = rd32(s + 16);
    if (cnt > 64)
        cnt = 64;
    for (uint32_t i = 0; i < cnt; i++) {
        const uint8_t *e = s + 20 + i * 16;
        if (e + 16 > s + g_sfo_len)
            break;
        uint32_t ko = koff + rd16(e), fmt = rd16(e + 2), len = rd32(e + 4), dp = doff + rd32(e + 12);
        if (ko >= g_sfo_len || dp > g_sfo_len || len > g_sfo_len - dp)
            continue;
        const char *key = (const char *)s + ko;
        int klen = (int)strnlen(key, g_sfo_len - ko);
        if (klen == 0 || klen >= 32)
            continue;
        char k[32];
        memcpy(k, key, klen);
        k[klen] = 0;
        j_key(&first, indent, k);
        if (fmt == 0x0404 && len >= 4) {
            j_u32(rd32(s + dp));
        } else {
            const char *v = (const char *)s + dp;
            int vlen = (int)strnlen(v, len);
            j_strn(v, vlen);
            if (!strcmp(k, "TITLE") && vlen < title_cap) { memcpy(title, v, vlen); title[vlen] = 0; }
            if (!strcmp(k, "DISC_ID") && vlen < id_cap) { memcpy(disc_id, v, vlen); disc_id[vlen] = 0; }
        }
    }
    j_raw(first ? "}" : "\n  }");
}

/* ----------------------------------------------------------- vc_build */

typedef struct { const char *name; const char *role; } extra_def_t;

static const extra_def_t k_extras[] = {
    { "ICON0.PNG", "icon" },          /* 144x80 XMB icon */
    { "ICON1.PMF", "icon_video" },    /* animated XMB icon */
    { "PIC0.PNG",  "overlay" },       /* info overlay */
    { "PIC1.PNG",  "background" },    /* 480x272 XMB background */
    { "SND0.AT3",  "music" },         /* XMB background music (ATRAC3) */
    { "PARAM.SFO", "param_sfo" },
};

int vc_build(vc_read_fn rd, void *ctx, uint32_t umd_type)
{
    static uint8_t pvd[UMD_SECTOR];
    static char umd_data[128];
    char vol_id[33] = "", sys_id[33] = "", publisher[129] = "", preparer[129] = "", app_id[129] = "";
    char created[32] = "";
    char game_id[16] = "", title[128] = "", sfo_id[16] = "";
    const char *content_dir = NULL;
    isoent_t root, cdir, e;
    struct { const extra_def_t *def; isoent_t ent; } found[sizeof(k_extras) / sizeof(k_extras[0])];
    int nfound = 0;

    g_nfiles = 0;
    g_nextras = 0;
    g_meta_len = 0;
    g_meta[0] = 0;
    g_sfo_len = 0;
    umd_data[0] = 0;
    g_next_cl = 2;
    vc_invalidate();

    /* Primary volume descriptor */
    if (rd(ctx, 16, pvd, 1) < 0)
        return -1;
    if (pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5) != 0)
        return -2;

    uint32_t iso_sectors = rd32(pvd + 0x50);
    iso_str(sys_id, pvd + 8, 32);
    iso_str(vol_id, pvd + 40, 32);
    iso_str(publisher, pvd + 318, 128);
    iso_str(preparer, pvd + 446, 128);
    iso_str(app_id, pvd + 574, 128);

    /* Creation date "YYYYMMDDHHMMSScc" -> ISO 8601 + FAT timestamps */
    const char *d = (const char *)pvd + 813;
    int dok = 1;
    for (int i = 0; i < 14; i++)
        if (!is_digit(d[i])) dok = 0;
    if (dok && num(d, 4) >= 1980) {
        uint32_t Y = num(d, 4), M = num(d + 4, 2), D = num(d + 6, 2);
        uint32_t h = num(d + 8, 2), m = num(d + 10, 2), s = num(d + 12, 2);
        snprintf(created, sizeof(created), "%04u-%02u-%02uT%02u:%02u:%02u",
                 (unsigned)Y, (unsigned)M, (unsigned)D, (unsigned)h, (unsigned)m, (unsigned)s);
        g_fdate = (uint16_t)(((Y - 1980) << 9) | (M << 5) | D);
        g_ftime = (uint16_t)((h << 11) | (m << 5) | (s / 2));
    } else {
        g_fdate = (uint16_t)(((2004 - 1980) << 9) | (12 << 5) | 12);   /* PSP launch day */
        g_ftime = 0;
    }

    /* Root directory record lives at PVD offset 156 */
    root.lba = rd32(pvd + 156 + 2);
    root.size = rd32(pvd + 156 + 10);

    /* UMD_DATA.BIN: "ULJS-00363|11225558CF3FD2BD|0001|G" */
    if (iso_find(rd, ctx, root.lba, root.size, "UMD_DATA.BIN", &e) == 0 && e.size > 0) {
        uint32_t n = e.size < sizeof(umd_data) - 1 ? e.size : sizeof(umd_data) - 1;
        if (rd(ctx, e.lba, g_sec, 1) >= 0) {
            memcpy(umd_data, g_sec, n);
            umd_data[n] = 0;
            for (uint32_t i = 0; i < n; i++)
                if ((unsigned char)umd_data[i] < 0x20) { umd_data[i] = 0; break; }
        }
    }
    {
        /* Product code: before the first '|' of UMD_DATA.BIN, else of PVD 0x373 */
        const char *src = umd_data[0] ? umd_data : (const char *)pvd + 0x373;
        int i = 0;
        while (i < (int)sizeof(game_id) - 1 && src[i] && src[i] != '|' &&
               (unsigned char)src[i] >= 0x20 && (unsigned char)src[i] < 0x7F && src[i] != ' ')
            { game_id[i] = src[i]; i++; }
        game_id[i] = 0;
    }

    /* Content directory: PSP_GAME (games), UMD_VIDEO / UMD_AUDIO (movies, music) */
    static const char *dirs[] = { "PSP_GAME", "UMD_VIDEO", "UMD_AUDIO" };
    for (unsigned i = 0; i < 3 && !content_dir; i++)
        if (iso_find(rd, ctx, root.lba, root.size, dirs[i], &cdir) == 0 && cdir.is_dir)
            content_dir = dirs[i];

    if (content_dir) {
        for (unsigned i = 0; i < sizeof(k_extras) / sizeof(k_extras[0]); i++) {
            if (iso_find(rd, ctx, cdir.lba, cdir.size, k_extras[i].name, &e) == 0 && !e.is_dir && e.size > 0) {
                found[nfound].def = &k_extras[i];
                found[nfound].ent = e;
                nfound++;
                if (!strcmp(k_extras[i].name, "PARAM.SFO")) {
                    int n = read_small_file(rd, ctx, &e, g_sfo, sizeof(g_sfo));
                    g_sfo_len = n > 0 ? (uint32_t)n : 0;
                }
            }
        }
    }

    /* Volume label: product code, FAT-safe, max 11 chars */
    memset(g_label, 0, sizeof(g_label));
    {
        const char *src = game_id[0] ? game_id : "PSP UMD";
        for (int i = 0; i < 11 && src[i]; i++) {
            char c = (char)upper(src[i]);
            g_label[i] = ((c >= 'A' && c <= 'Z') || is_digit(c) || c == '-' || c == '_' || c == ' ') ? c : '_';
        }
    }

    /* ---- allocate files: ISO first (cluster 2), then EXTRAS/ ---- */
    vfile_t *iso = add_file("UMD9660.ISO", K_UMD, iso_sectors * UMD_SECTOR, 0, NULL);
    if (!iso)
        return -3;
    vfile_t *xdir = add_file("EXTRAS", K_RAM, sizeof(g_extras_dir), 0, g_extras_dir);
    vfile_t *meta = add_file("metadata.json", K_RAM, 0, 0, (const uint8_t *)g_meta);
    vfile_t *xf[sizeof(k_extras) / sizeof(k_extras[0])];
    for (int i = 0; i < nfound; i++)
        xf[i] = add_file(found[i].def->name, K_UMD, found[i].ent.size, found[i].ent.lba, NULL);

    /* ---- volume icon files (only if the disc has ICON0.PNG) ---- */
    vfile_t *icns = NULL, *ad = NULL, *ico = NULL, *inf = NULL;
    g_icon_len = 0;
    for (int i = 0; i < nfound; i++) {
        if (!strcmp(found[i].def->name, "ICON0.PNG")) {
            int n = read_small_file(rd, ctx, &found[i].ent, g_icon, sizeof(g_icon));
            if (n > 8 && !memcmp(g_icon, "\x89PNG", 4))
                g_icon_len = (uint32_t)n;
        }
    }
    if (g_icon_len) {
        /* macOS: 'icns' container with one PNG-compressed 256px slot */
        memcpy(g_icns_hdr, "icns", 4);
        be32(g_icns_hdr + 4, 16 + g_icon_len);
        memcpy(g_icns_hdr + 8, "ic08", 4);
        be32(g_icns_hdr + 12, 8 + g_icon_len);
        if ((icns = add_file(".VolumeIcon.icns", K_RAM, 16 + g_icon_len, 0, g_icon)))
            icns->pre = g_icns_hdr, icns->pre_len = 16;

        /* macOS: AppleDouble for the root folder with FinderInfo
         * kHasCustomIcon. Same shape macOS writes itself: FinderInfo +
         * (empty) resource fork entries, 4 KiB. xnu rejects files shorter
         * than its two-entry header. */
        memset(g_appledouble, 0, sizeof(g_appledouble));
        be32(g_appledouble + 0, 0x00051607);            /* magic   */
        be32(g_appledouble + 4, 0x00020000);            /* version */
        memcpy(g_appledouble + 8, "Mac OS X        ", 16);
        g_appledouble[25] = 2;                          /* 2 entries */
        be32(g_appledouble + 26, 9);                    /* FinderInfo */
        be32(g_appledouble + 30, 0x32);
        be32(g_appledouble + 34, 32);
        be32(g_appledouble + 38, 2);                    /* resource fork */
        be32(g_appledouble + 42, sizeof(g_appledouble));
        be32(g_appledouble + 46, 0);
        g_appledouble[0x32 + 8] = 0x04;                 /* fdFlags = 0x0400 */
        ad = add_file("._.", K_RAM, sizeof(g_appledouble), 0, g_appledouble);

        /* Windows: ICO wrapping the PNG; autorun.inf icon= and label= */
        memset(g_ico_hdr, 0, sizeof(g_ico_hdr));
        g_ico_hdr[2] = 1; g_ico_hdr[4] = 1;             /* type icon, 1 image */
        g_ico_hdr[6] = 144; g_ico_hdr[7] = 80;          /* ICON0 is 144x80 */
        g_ico_hdr[10] = 1; g_ico_hdr[12] = 32;          /* planes, bpp */
        le32(g_ico_hdr + 14, g_icon_len);
        le32(g_ico_hdr + 18, sizeof(g_ico_hdr));
        if ((ico = add_file("GAME.ICO", K_RAM, sizeof(g_ico_hdr) + g_icon_len, 0, g_icon)))
            ico->pre = g_ico_hdr, ico->pre_len = sizeof(g_ico_hdr);
    }

    /* ---- metadata.json ---- */
    {
        int first = 1;
        const char *I = "  ";
        j_raw("{");
        j_key(&first, I, "schema");      j_str("psp-umd-streamer/metadata");
        j_key(&first, I, "version");     j_u32(1);
        j_key(&first, I, "media");       j_str("umd");
        j_key(&first, I, "umd_type");    j_str(umd_type_str(umd_type));
        j_key(&first, I, "volume");      j_str(g_label);
        j_key(&first, I, "product_code");j_str(game_id);

        /* PARAM.SFO is emitted below; pull TITLE first so it can lead. */
        uint32_t save = g_meta_len;
        emit_sfo("    ", title, sizeof(title), sfo_id, sizeof(sfo_id));
        g_meta_len = save;
        g_meta[g_meta_len] = 0;

        j_key(&first, I, "title");       j_str(title);
        const char *reg = region_of(game_id[0] ? game_id : sfo_id);
        strncpy(g_title, title, sizeof(g_title) - 1);
        g_title[sizeof(g_title) - 1] = 0;
        g_region = reg;
        g_iso_bytes = (uint64_t)iso_sectors * UMD_SECTOR;
        j_key(&first, I, "region");      if (reg) j_str(reg); else j_raw("null");
        j_key(&first, I, "image");       j_str("UMD9660.ISO");
        j_key(&first, I, "content_dir"); if (content_dir) j_str(content_dir); else j_raw("null");

        /* Artwork / audio by role, paths relative to the volume root */
        j_key(&first, I, "assets");
        j_raw("{");
        {
            int f2 = 1;
            for (int i = 0; i < nfound; i++) {
                if (!xf[i] || !strcmp(found[i].def->role, "param_sfo"))
                    continue;
                char path[32];
                snprintf(path, sizeof(path), "EXTRAS/%s", found[i].def->name);
                j_key(&f2, "    ", found[i].def->role);
                j_str(path);
            }
            j_raw(f2 ? "}" : "\n  }");
        }

        j_key(&first, I, "disc");
        {
            int f2 = 1;
            j_raw("{");
            j_key(&f2, "    ", "sectors");    j_u32(iso_sectors);
            j_key(&f2, "    ", "size_bytes"); j_u64((uint64_t)iso_sectors * UMD_SECTOR);
            j_key(&f2, "    ", "umd_data");   j_str(umd_data);
            /* UMD_DATA.BIN fields: product code | disc hash | disc number | type */
            const char *p = umd_data;
            static const char *names[] = { "umd_data_product", "umd_data_hash", "umd_data_disc", "umd_data_flags" };
            for (int fi = 0; fi < 4 && *p; fi++) {
                const char *q = strchr(p, '|');
                int n = q ? (int)(q - p) : (int)strlen(p);
                j_key(&f2, "    ", names[fi]);
                j_strn(p, n);
                p = q ? q + 1 : p + n;
            }
            j_raw("\n  }");
        }

        j_key(&first, I, "iso9660");
        {
            int f2 = 1;
            j_raw("{");
            j_key(&f2, "    ", "system_id");      j_str(sys_id);
            j_key(&f2, "    ", "volume_id");      j_str(vol_id);
            j_key(&f2, "    ", "publisher");      j_str(publisher);
            j_key(&f2, "    ", "data_preparer");  j_str(preparer);
            j_key(&f2, "    ", "application_id"); j_str(app_id);
            j_key(&f2, "    ", "created");        if (created[0]) j_str(created); else j_raw("null");
            j_raw("\n  }");
        }

        j_key(&first, I, "param_sfo");
        emit_sfo("    ", title, sizeof(title), sfo_id, sizeof(sfo_id));

        j_key(&first, I, "files");
        j_raw("[");
        {
            int f2 = 1;
            for (int i = 0; i < g_nfiles; i++) {
                const vfile_t *f = &g_files[i];
                if (f == xdir || f == meta || f == icns || f == ad || f == ico)
                    continue;
                char path[32];
                snprintf(path, sizeof(path), f == iso ? "%s" : "EXTRAS/%s", f->name);
                j_raw(f2 ? "\n    {\"path\": " : ",\n    {\"path\": ");
                f2 = 0;
                j_str(path);
                j_raw(", \"size\": ");
                j_u32(f->size);
                j_raw("}");
            }
            j_raw("\n  ]");
        }
        j_raw("\n}\n");
    }
    /* metadata.json was allocated one cluster; g_meta (8 KiB) always fits. */
    if (meta)
        meta->size = g_meta_len;

    /* autorun.inf (UTF-16LE so Japanese titles survive): icon + full title */
    if (ico) {
        uint32_t n = 0;
        g_autorun[n++] = 0xFF; g_autorun[n++] = 0xFE;   /* BOM */
        n = put_utf16(g_autorun, n, sizeof(g_autorun), "[autorun]\r\nicon=GAME.ICO\r\nlabel=");
        n = put_utf16(g_autorun, n, sizeof(g_autorun), title[0] ? title : g_label);
        n = put_utf16(g_autorun, n, sizeof(g_autorun), "\r\n");
        g_autorun_len = n;
        inf = add_file("AUTORUN.INF", K_RAM, g_autorun_len, 0, g_autorun);
    }

    /* ---- boot sector ---- */
    static const uint8_t bs[0x3E] = {
        0xEB, 0x3C, 0x90, 'M', 'A', 'R', 'C', 'H', ' ', '3', '3',
        0x00, 0x02,             /* 512 bytes/sector   */
        SPC,                    /* sectors/cluster    */
        RESERVED, 0x00,         /* reserved sectors   */
        0x02,                   /* FAT copies         */
        0x00, 0x02,             /* 512 root entries   */
        0x00, 0x00,             /* total16 (use 32)   */
        0xF8,                   /* media: fixed disk  */
        FAT_SECTORS, 0x00,      /* sectors per FAT    */
        0x3F, 0x00, 0xFF, 0x00, /* CHS geometry       */
        0, 0, 0, 0,             /* hidden sectors     */
        0x00, 0xF8, 0x3C, 0x00, /* total32 = 0x3CF800 */
        0x00, 0x00, 0x29,       /* drive, res, ext sig*/
        0, 0, 0, 0,             /* serial (below)     */
        ' ',' ',' ',' ',' ',' ',' ',' ',' ',' ',' ',
        'F','A','T','1','6',' ',' ',' ',
    };
    memset(g_boot, 0, sizeof(g_boot));
    memcpy(g_boot, bs, sizeof(bs));
    {
        /* Serial: from the disc hash so each disc looks like a distinct volume */
        uint32_t serial = 0;
        const char *h = strchr(umd_data, '|');
        if (h) {
            for (int i = 1; i <= 8 && h[i]; i++) {
                char c = (char)upper(h[i]);
                serial = (serial << 4) | (uint32_t)(is_digit(c) ? c - '0' : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 0);
            }
        }
        if (!serial)
            for (int i = 0; i < 0x80; i++) serial = serial * 31 + pvd[0x370 + i];
        le32(g_boot + 0x27, serial);
    }
    memcpy(g_boot + 0x2B, "           ", 11);
    memcpy(g_boot + 0x2B, g_label, strlen(g_label));
    g_boot[0x1FE] = 0x55;
    g_boot[0x1FF] = 0xAA;

    /* ---- root directory: label, UMD9660.ISO, EXTRAS/ ---- */
    memset(g_root, 0, sizeof(g_root));
    {
        char sfn[11];
        uint8_t *p = g_root;
        memset(sfn, ' ', 11);
        memcpy(sfn, g_label, strlen(g_label));
        put_entry(p, sfn, ATTR_VOL, 0, 0);                           p += 32;
        make_sfn("UMD9660.ISO", sfn);
        put_entry(p, sfn, ATTR_RO | ATTR_ARC, iso->cl0, iso->size);  p += 32;
        if (xdir) {
            make_sfn("EXTRAS", sfn);
            put_entry(p, sfn, ATTR_RO | ATTR_DIR, xdir->cl0, 0);         p += 32;
        }
        /* Volume icon plumbing, hidden on every OS. */
        if (icns) {
            memcpy(sfn, "VOLUME~1ICN", 11);
            p += 32 * put_lfn(p, ".VolumeIcon.icns", sfn);
            put_entry(p, sfn, ATTR_RO | ATTR_HID, icns->cl0, icns->size);  p += 32;
        }
        if (ad) {
            memcpy(sfn, "_~1        ", 11);
            /* The root folder's AppleDouble ("._." = AppleDouble of "."). */
            p += 32 * put_lfn(p, "._.", sfn);
            put_entry(p, sfn, ATTR_RO | ATTR_HID, ad->cl0, ad->size);      p += 32;
        }
        if (ico) {
            make_sfn("GAME.ICO", sfn);
            put_entry(p, sfn, ATTR_RO | ATTR_HID, ico->cl0, ico->size);    p += 32;
        }
        if (inf) {
            make_sfn("AUTORUN.INF", sfn);
            put_entry(p, sfn, ATTR_RO | ATTR_HID, inf->cl0, inf->size);    p += 32;
        }
    }

    /* ---- EXTRAS/ ---- */
    memset(g_extras_dir, 0, sizeof(g_extras_dir));
    if (xdir) {
        char sfn[11];
        uint8_t *p = g_extras_dir;
        memcpy(sfn, ".          ", 11);
        put_entry(p, sfn, ATTR_DIR, xdir->cl0, 0);  p += 32;
        memcpy(sfn, "..         ", 11);
        put_entry(p, sfn, ATTR_DIR, 0, 0);          p += 32;
        if (meta) {
            memcpy(sfn, "METADA~1JSO", 11);
            p += 32 * put_lfn(p, "metadata.json", sfn);
            put_entry(p, sfn, ATTR_RO | ATTR_ARC, meta->cl0, meta->size);  p += 32;
            g_nextras++;
        }
        for (int i = 0; i < nfound; i++) {
            if (!xf[i] || make_sfn(xf[i]->name, sfn) < 0)
                continue;
            put_entry(p, sfn, ATTR_RO | ATTR_ARC, xf[i]->cl0, xf[i]->size);  p += 32;
            g_nextras++;
        }
    }

    return 0;
}

/* ------------------------------------------------------------ vc_read */

void vc_invalidate(void) { g_cache_lba = -1; }

static void fat_sector(uint32_t fs, uint8_t *out)
{
    for (uint32_t i = 0; i < VC_SECTOR / 2; i++) {
        uint32_t c = fs * (VC_SECTOR / 2) + i;
        uint16_t v = 0;
        if (c == 0) {
            v = 0xFFF8;
        } else if (c == 1) {
            v = 0xFFFF;
        } else {
            const vfile_t *f = find_cluster(c);
            if (f)
                v = (c == f->cl0 + f->ncl - 1) ? 0xFFFF : (uint16_t)(c + 1);
        }
        le16(out + i * 2, v);
    }
}

static int umd_cached(vc_read_fn rd, void *ctx, uint32_t lba)
{
    if (g_cache_lba == (int64_t)lba)
        return 0;
    int r = rd(ctx, lba, g_cache, 1);
    if (r < 0) {
        g_cache_lba = -1;
        return r;
    }
    g_cache_lba = lba;
    return 0;
}

int vc_read(vc_read_fn rd, void *ctx, uint32_t vsec, uint8_t *out, uint32_t count)
{
    while (count > 0) {
        if (vsec >= TOTAL_SECTORS) {
            memset(out, 0, VC_SECTOR);
        } else if (vsec == 0) {
            memcpy(out, g_boot, VC_SECTOR);
        } else if (vsec >= FAT1_SEC && vsec < FAT2_SEC) {
            fat_sector(vsec - FAT1_SEC, out);
        } else if (vsec >= FAT2_SEC && vsec < ROOT_SEC) {
            fat_sector(vsec - FAT2_SEC, out);
        } else if (vsec >= ROOT_SEC && vsec < DATA_SEC) {
            memcpy(out, g_root + (vsec - ROOT_SEC) * VC_SECTOR, VC_SECTOR);
        } else if (vsec >= DATA_SEC) {
            uint32_t rel = vsec - DATA_SEC;
            uint32_t c = 2 + rel / SPC;
            const vfile_t *f = find_cluster(c);
            uint32_t off = f ? (c - f->cl0) * CLUSTER_BYTES + (rel % SPC) * VC_SECTOR : 0;

            if (!f || off >= f->size) {
                memset(out, 0, VC_SECTOR);
            } else if (f->kind == K_RAM) {
                uint32_t n = f->size - off;
                if (n > VC_SECTOR) n = VC_SECTOR;
                for (uint32_t i = 0; i < n; i++) {
                    uint32_t o = off + i;
                    out[i] = o < f->pre_len ? f->pre[o] : f->ram[o - f->pre_len];
                }
                if (n < VC_SECTOR) memset(out + n, 0, VC_SECTOR - n);
            } else {
                uint32_t lba = f->lba + off / UMD_SECTOR;
                uint32_t sub = (off % UMD_SECTOR) / VC_SECTOR;
                uint32_t file_secs = (f->size + UMD_SECTOR - 1) / UMD_SECTOR;
                uint32_t left_in_file = file_secs - off / UMD_SECTOR;
                uint32_t whole = count / (UMD_SECTOR / VC_SECTOR);

                if (sub == 0 && whole > 0) {
                    /* Fast path: whole UMD sectors straight into the output. */
                    uint32_t n = whole < left_in_file ? whole : left_in_file;
                    int r = rd(ctx, lba, out, n);
                    if (r < 0)
                        return r;
                    uint32_t secs = n * (UMD_SECTOR / VC_SECTOR);
                    out += secs * VC_SECTOR;
                    vsec += secs;
                    count -= secs;
                    continue;
                }
                int r = umd_cached(rd, ctx, lba);
                if (r < 0)
                    return r;
                memcpy(out, g_cache + sub * VC_SECTOR, VC_SECTOR);
            }
        } else {
            memset(out, 0, VC_SECTOR);   /* reserved sectors 1..7 */
        }
        out += VC_SECTOR;
        vsec++;
        count--;
    }
    return 0;
}

uint32_t    vc_total_sectors(void) { return TOTAL_SECTORS; }
const char *vc_title(void)         { return g_title; }
const char *vc_region(void)        { return g_region; }
uint64_t    vc_iso_bytes(void)     { return g_iso_bytes; }
const char *vc_label(void)         { return g_label; }
int         vc_extra_count(void)   { return g_nextras; }
const char *vc_metadata(void)      { return g_meta; }
