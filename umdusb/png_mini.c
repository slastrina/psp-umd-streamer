/* png_mini: see png_mini.h */
#include "png_mini.h"
#include <string.h>

static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

typedef struct {
    uint32_t w, h;
    uint8_t  depth, ctype, interlace;
    uint32_t idat_len;           /* total compressed bytes */
    const uint8_t *plte;
    uint32_t plte_len;
    const uint8_t *trns;
    uint32_t trns_len;
} hdr_t;

static int channels(uint8_t ctype)
{
    switch (ctype) {
    case 0: return 1;   /* grey       */
    case 2: return 3;   /* RGB        */
    case 3: return 1;   /* palette    */
    case 4: return 2;   /* grey+alpha */
    case 6: return 4;   /* RGBA       */
    default: return 0;
    }
}

static int parse(const uint8_t *p, uint32_t len, hdr_t *h)
{
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    memset(h, 0, sizeof(*h));
    if (len < 33 || memcmp(p, sig, 8) != 0)
        return -1;
    uint32_t off = 8;
    int have_ihdr = 0;
    while (off + 12 <= len) {
        uint32_t n = be32(p + off);
        const uint8_t *type = p + off + 4, *data = p + off + 8;
        if (n > len - off - 12)
            return -2;
        if (!memcmp(type, "IHDR", 4) && n >= 13) {
            h->w = be32(data);
            h->h = be32(data + 4);
            h->depth = data[8];
            h->ctype = data[9];
            h->interlace = data[12];
            have_ihdr = 1;
        } else if (!memcmp(type, "PLTE", 4)) {
            h->plte = data; h->plte_len = n;
        } else if (!memcmp(type, "tRNS", 4)) {
            h->trns = data; h->trns_len = n;
        } else if (!memcmp(type, "IDAT", 4)) {
            h->idat_len += n;
        } else if (!memcmp(type, "IEND", 4)) {
            break;
        }
        off += 12 + n;
    }
    if (!have_ihdr || h->depth != 8 || !channels(h->ctype) || h->interlace != 0)
        return -3;                                   /* unsupported */
    if (h->w == 0 || h->h == 0 || h->w > 1024 || h->h > 1024 || h->idat_len < 2)
        return -4;
    if (h->ctype == 3 && (!h->plte || h->plte_len < 3))
        return -5;
    return 0;
}

int png_info(const uint8_t *png, uint32_t len, uint32_t *w, uint32_t *h)
{
    hdr_t hd;
    if (parse(png, len, &hd) < 0)
        return -1;
    *w = hd.w;
    *h = hd.h;
    return 0;
}

/* scratch = [concatenated IDAT][filtered rows: h * (1 + w*ch)] */
uint32_t png_scratch_size(const uint8_t *png, uint32_t len)
{
    hdr_t hd;
    if (parse(png, len, &hd) < 0)
        return 0;
    uint32_t idat = (hd.idat_len + 3) & ~3u;
    return idat + hd.h * (1 + hd.w * channels(hd.ctype));
}

static uint8_t paeth(int a, int b, int c)
{
    int p = a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;
    return (uint8_t)((pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c));
}

int png_decode(const uint8_t *png, uint32_t len, uint8_t *rgba,
               uint8_t *scratch, png_inflate_fn inflate)
{
    hdr_t hd;
    if (parse(png, len, &hd) < 0)
        return -1;
    int ch = channels(hd.ctype);
    uint32_t stride = hd.w * ch;
    uint32_t raw_len = hd.h * (1 + stride);
    uint8_t *idat = scratch;
    uint8_t *raw = scratch + ((hd.idat_len + 3) & ~3u);

    /* Gather IDAT chunks */
    uint32_t off = 8, got = 0;
    while (off + 12 <= len) {
        uint32_t n = be32(png + off);
        if (!memcmp(png + off + 4, "IDAT", 4)) {
            memcpy(idat + got, png + off + 8, n);
            got += n;
        } else if (!memcmp(png + off + 4, "IEND", 4)) {
            break;
        }
        off += 12 + n;
    }

    /* zlib wrapper: 2-byte header, then raw DEFLATE */
    if ((idat[0] & 0x0F) != 8)
        return -6;
    int r = inflate(raw, raw_len, idat + 2, got - 2);
    if (r < (int)raw_len)
        return -7;

    /* Unfilter in place */
    for (uint32_t y = 0; y < hd.h; y++) {
        uint8_t *row = raw + y * (1 + stride);
        uint8_t ft = row[0];
        uint8_t *cur = row + 1;
        const uint8_t *up = y ? raw + (y - 1) * (1 + stride) + 1 : NULL;
        for (uint32_t x = 0; x < stride; x++) {
            int a = x >= (uint32_t)ch ? cur[x - ch] : 0;
            int b = up ? up[x] : 0;
            int c = (up && x >= (uint32_t)ch) ? up[x - ch] : 0;
            switch (ft) {
            case 0: break;
            case 1: cur[x] += a; break;
            case 2: cur[x] += b; break;
            case 3: cur[x] += (uint8_t)((a + b) >> 1); break;
            case 4: cur[x] += paeth(a, b, c); break;
            default: return -8;
            }
        }
    }

    /* Expand to RGBA */
    for (uint32_t y = 0; y < hd.h; y++) {
        const uint8_t *s = raw + y * (1 + stride) + 1;
        uint8_t *d = rgba + y * hd.w * 4;
        for (uint32_t x = 0; x < hd.w; x++, d += 4) {
            switch (hd.ctype) {
            case 0: d[0] = d[1] = d[2] = s[x]; d[3] = 255; break;
            case 4: d[0] = d[1] = d[2] = s[x * 2]; d[3] = s[x * 2 + 1]; break;
            case 2: d[0] = s[x * 3]; d[1] = s[x * 3 + 1]; d[2] = s[x * 3 + 2]; d[3] = 255; break;
            case 6: memcpy(d, s + x * 4, 4); break;
            case 3: {
                uint32_t i = s[x];
                if (i * 3 + 2 < hd.plte_len) {
                    d[0] = hd.plte[i * 3]; d[1] = hd.plte[i * 3 + 1]; d[2] = hd.plte[i * 3 + 2];
                } else {
                    d[0] = d[1] = d[2] = 0;
                }
                d[3] = (hd.trns && i < hd.trns_len) ? hd.trns[i] : 255;
                break;
            }
            }
        }
    }
    return 0;
}
