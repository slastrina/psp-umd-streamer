/*
 * png_mini: tiny PNG decoder for the status screen (XMB ICON0.PNG).
 * Supports 8-bit truecolour (RGB/RGBA), greyscale(+alpha) and palette images,
 * non-interlaced. Inflate is supplied by the caller so the same code runs on
 * the PSP (sceKernelDeflateDecompress) and on the host (zlib) for tests.
 */
#ifndef PNG_MINI_H
#define PNG_MINI_H

#include <stdint.h>

/* Inflate a raw DEFLATE stream (no zlib header). Returns bytes written or < 0. */
typedef int (*png_inflate_fn)(uint8_t *dst, uint32_t dst_size, const uint8_t *src, uint32_t src_size);

/* Returns 0 and the image size if `png` is a PNG this decoder can handle. */
int png_info(const uint8_t *png, uint32_t len, uint32_t *w, uint32_t *h);

/* Bytes of scratch memory png_decode needs for this image. */
uint32_t png_scratch_size(const uint8_t *png, uint32_t len);

/* Decode into `rgba` (w*h*4 bytes, R,G,B,A order). `scratch` must hold
 * png_scratch_size() bytes. Returns 0 or a negative error. */
int png_decode(const uint8_t *png, uint32_t len, uint8_t *rgba,
               uint8_t *scratch, png_inflate_fn inflate);

#endif
