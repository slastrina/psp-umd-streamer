/* Host test for png_mini: decode a PNG with zlib as the inflater and write
 * raw RGBA (w, h as two little-endian u32 first) for comparison.
 *   host_png <in.png> <out.rgba>
 */
#include "../umdusb/png_mini.h"
#include <stdio.h>
#include <stdlib.h>
#include <zlib.h>

static int zinflate(uint8_t *dst, uint32_t dst_size, const uint8_t *src, uint32_t src_size)
{
    z_stream z = {0};
    if (inflateInit2(&z, -15) != Z_OK)
        return -1;
    z.next_in = (Bytef *)src;
    z.avail_in = src_size;
    z.next_out = dst;
    z.avail_out = dst_size;
    int r = inflate(&z, Z_FINISH);
    uint32_t out = dst_size - z.avail_out;
    inflateEnd(&z);
    return (r == Z_STREAM_END || r == Z_OK || r == Z_BUF_ERROR) ? (int)out : -1;
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s in.png out.rgba\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *png = malloc(n);
    fread(png, 1, n, f);
    fclose(f);

    uint32_t w, h;
    if (png_info(png, n, &w, &h) < 0) { fprintf(stderr, "unsupported png\n"); return 1; }
    uint8_t *scratch = malloc(png_scratch_size(png, n));
    uint8_t *rgba = malloc(w * h * 4);
    int r = png_decode(png, n, rgba, scratch, zinflate);
    if (r < 0) { fprintf(stderr, "decode failed: %d\n", r); return 1; }

    FILE *o = fopen(argv[2], "wb");
    uint32_t dims[2] = { w, h };
    fwrite(dims, 4, 2, o);
    fwrite(rgba, 1, w * h * 4, o);
    fclose(o);
    printf("%s: %ux%u ok\n", argv[1], w, h);
    return 0;
}
