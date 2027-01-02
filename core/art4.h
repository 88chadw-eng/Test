/* EASEL-1 compact artwork: 16-colour indexed pixels, two per byte.
 *
 * Asset layout is deliberately simple and byte-addressable on the FM-1:
 *   byte 0..47: 16 RGB888 palette entries (R,G,B)
 *   byte 48.. : row-major pixel indices, high nibble first
 *
 * Keep this decoder independent of the drawing and presentation code. The
 * device and browser ports can share it without changing H1's 8-bit vector
 * framebuffer or its dirty-rectangle contract.
 */
#pragma once
#include <stdint.h>

#define H1_ART4_PALETTE_BYTES 48u

typedef struct H1Art4 {
    const uint8_t *bytes;
    uint16_t width;
    uint16_t height;
} H1Art4;

/* Number of bytes occupied by the packed pixel plane. */
static inline uint32_t h1_art4_pixel_bytes(const H1Art4 *art)
{
    uint32_t pixels;
    if (!art)
        return 0;
    pixels = (uint32_t)art->width * (uint32_t)art->height;
    return (pixels + 1u) >> 1;
}

/* Return one palette index. Out-of-range coordinates return palette index zero. */
static inline uint8_t h1_art4_index(const H1Art4 *art, uint16_t x, uint16_t y)
{
    uint32_t p;
    uint8_t pair;
    if (!art || !art->bytes || x >= art->width || y >= art->height)
        return 0;
    p = (uint32_t)y * (uint32_t)art->width + (uint32_t)x;
    pair = art->bytes[H1_ART4_PALETTE_BYTES + (p >> 1)];
    return (uint8_t)((p & 1u) ? (pair & 15u) : (pair >> 4));
}

/* Convert one palette entry to RGB565, matching the FM-1 panel format. */
static inline uint16_t h1_art4_colour(const H1Art4 *art, uint8_t index)
{
    const uint8_t *p;
    uint32_t r, g, b;
    if (!art || !art->bytes)
        return 0;
    p = art->bytes + (uint32_t)(index & 15u) * 3u;
    r = p[0]; g = p[1]; b = p[2];
    return (uint16_t)(((r * 31u / 255u) << 11) |
                      ((g * 63u / 255u) << 5) |
                      (b * 31u / 255u));
}

/* Read a pixel directly as RGB565; useful for the port-side compositor. */
static inline uint16_t h1_art4_pixel(const H1Art4 *art, uint16_t x, uint16_t y)
{
    return h1_art4_colour(art, h1_art4_index(art, x, y));
}

/* Copy an artwork image into an RGB565 framebuffer, clipping at its edges.
 * The artwork is opaque: palette index zero is a real colour, not a mask.
 * dst_stride is measured in uint16_t pixels; dx/dy may be negative.
 * Returns the number of pixels written. */
static inline uint32_t h1_art4_blit(uint16_t *dst, uint16_t dst_width,
                                    uint16_t dst_height, uint16_t dst_stride,
                                    const H1Art4 *art, int16_t dx, int16_t dy)
{
    uint32_t written = 0;
    uint16_t sy, sx;
    if (!dst || !art || !art->bytes || dst_stride < dst_width)
        return 0;
    for (sy = 0; sy < art->height; sy++) {
        int32_t y = (int32_t)dy + (int32_t)sy;
        if (y < 0 || y >= dst_height)
            continue;
        for (sx = 0; sx < art->width; sx++) {
            int32_t x = (int32_t)dx + (int32_t)sx;
            if (x < 0 || x >= dst_width)
                continue;
            dst[(uint32_t)y * dst_stride + (uint32_t)x] =
                h1_art4_pixel(art, sx, sy);
            written++;
        }
    }
    return written;
}

/* Composite only the intersection of an artwork image and a screen rectangle.
 * The destination is the rectangle-sized RGB565 band (stride in pixels); screen_x/y
 * locate its top-left on the full screen. This lets slow panels retain H1's dirty
 * rectangle transfer without needing a second full-screen colour buffer. */
static inline uint32_t h1_art4_blit_rect(uint16_t *dst, uint16_t rect_width,
                                         uint16_t rect_height, uint16_t dst_stride,
                                         const H1Art4 *art, int16_t art_x, int16_t art_y,
                                         int16_t screen_x, int16_t screen_y)
{
    uint32_t written = 0;
    uint16_t y, x;
    if (!dst || !art || !art->bytes || dst_stride < rect_width)
        return 0;
    for (y = 0; y < rect_height; y++) {
        int32_t ay = (int32_t)screen_y + y - (int32_t)art_y;
        if (ay < 0 || ay >= art->height)
            continue;
        for (x = 0; x < rect_width; x++) {
            int32_t ax = (int32_t)screen_x + x - (int32_t)art_x;
            if (ax < 0 || ax >= art->width)
                continue;
            dst[(uint32_t)y * dst_stride + x] =
                h1_art4_pixel(art, (uint16_t)ax, (uint16_t)ay);
            written++;
        }
    }
    return written;
}
