/* The ODD Ball's map (core/ui.c h1_oddball_midi). Run by tests/run_tests.sh: the core alone. */
#include <stdio.h>
#include "../core/internal.h"
#include "../core/h1.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static int loud(void)                            /* renders half a second: did anything sound? */
{
    static int32_t out[512];
    int i, j, any = 0;
    for (i = 0; i < 86; i++) {
        h1_render(out, 256);
        for (j = 0; j < 512; j++)
            any |= out[j] > 1000 || out[j] < -1000;
    }
    return any;
}

int main(void)
{
    int n, k, was;
    h1_init(44100);
    loud();
    for (n = 0; n <= 2; n++) {                   /* tap, shake, twist */
        h1_oddball_midi(0x90, (uint8_t)n, 100);
        CHECK(loud());
        for (k = 0; k < 20; k++)
            loud();
    }
    for (n = 0; n < 4; n++) {                    /* X, Y, Z, movement to the four knobs */
        was = KNOBS_NOW(st.inst)[n];
        h1_oddball_midi(0xB0, (uint8_t)(3 + n), 20);
        CHECK(KNOBS_NOW(st.inst)[n] == was);     /* the first reading moves nothing */
        h1_oddball_midi(0xB0, (uint8_t)(3 + n), 127);
        CHECK(KNOBS_NOW(st.inst)[n] == 100);
    }
    h1_oddball_midi(0xB0, 0, 127);
    CHECK(eng_wheel > 0.99f);
    h1_oddball_midi(0xB0, 1, 127);
    CHECK(eng_bend > 1.99f);
    was = st.inst;
    h1_oddball_midi(0xB0, 7, 0);                 /* volume: dropped */
    CHECK(st.inst == was);
    h1_oddball_gone();
    CHECK(eng_wheel == 0.0f && eng_bend == 0.0f);
    printf("oddball: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
