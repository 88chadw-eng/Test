#include <assert.h>
#include <stdint.h>
#include "../core/art4.h"

int main(void)
{
    /* 16 RGB entries followed by three indices: 1, 2, 15. */
    static const uint8_t packed[50] = {
        255,0,0, 0,255,0, 0,0,255,
        [48] = 0x12, [49] = 0xf0
    };
    const H1Art4 art = {packed, 3, 1};
    assert(h1_art4_pixel_bytes(&art) == 2);
    assert(h1_art4_index(&art, 0, 0) == 1);
    assert(h1_art4_index(&art, 1, 0) == 2);
    assert(h1_art4_index(&art, 2, 0) == 15);
    assert(h1_art4_index(&art, 3, 0) == 0);
    assert(h1_art4_index(&art, 0, 1) == 0);
    assert(h1_art4_colour(&art, 1) == 0x07e0); /* palette entry 1: green */
    assert(h1_art4_colour(&art, 0) == 0xf800); /* palette entry 0: red */
    assert(h1_art4_pixel(&art, 0, 0) == 0x07e0);
    assert(h1_art4_pixel(&art, 2, 0) == 0x0000); /* unset entry 15 is black */
    {
        uint16_t screen[6] = {0};
        assert(h1_art4_blit(screen, 3, 2, 3, &art, -1, 1) == 2);
        assert(screen[3] == 0x001f);
        assert(screen[4] == 0x0000);
        assert(screen[0] == 0);
        assert(h1_art4_blit(screen, 3, 2, 3, &art, 0, 0) == 3);
        assert(screen[0] == 0x07e0);
        assert(screen[1] == 0x001f);
    }
    {
        /* A panel dirty rectangle beginning one pixel into the artwork. */
        uint16_t band[4] = {0x1234, 0x1234, 0x1234, 0x1234};
        assert(h1_art4_blit_rect(band, 2, 2, 2, &art, 0, 0, 1, 0) == 2);
        assert(band[0] == 0x001f);
        assert(band[1] == 0x0000);
        assert(band[2] == 0x1234);
        assert(band[3] == 0x1234);
    }
    assert(h1_art4_blit_rect(0, 2, 2, 2, &art, 0, 0, 0, 0) == 0);
    assert(h1_art4_blit(0, 3, 2, 3, &art, 0, 0) == 0);
    assert(h1_art4_pixel_bytes(0) == 0);
    assert(h1_art4_index(0, 0, 0) == 0);
    assert(h1_art4_colour(0, 0) == 0);
    return 0;
}
