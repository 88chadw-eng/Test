/* h1 on the FM-1: the app's half of fm1-base's contract (device/unity.c includes this, then app.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "h1"
#define APP_SPLASH                       /* no paper splash: the screen stays the bezel's black until the */
void app_splash(void);                   /* instrument comes up */
#define APP_SPLASH_RGB RGB(0, 0, 0)
/* the platform's own canvas (its update, crash and safe-mode screens draw text a strip at a time): a strip of
 * 48 rows is enough, and the pool needs the rest for the framebuffer and the delay lines */
#define APP_CANVAS_PX (240u * 48u)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms */
#define APP_USB_HOST_NAME                /* the USB host reads a keyboard's name, to show when it connects */
#define APP_BTDEV                        /* Bluetooth MIDI device selection (lib/btdev) */

/* Store object numbers remain stable across updates. Bluetooth gets two sectors at the bottom of the app data
 * area, below the loop ring (0xC8000..0xDBFFF); it does not displace the legacy loop object at 0xDE000 or the
 * panel calibration at 0xDC000. Each object is an A/B pair of 4 KiB sectors. */
enum { OBJ_STATE, OBJ_PANEL, OBJ_LOOP, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0x97000u}

#ifdef PLAT_HOST                         /* the host simulator's script: "badstart" (app.c) */
#define APP_HOST_CMD
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
#endif

/* SysEx from the computer: the loop asked for as a .mid's makings (app.c, export) */
#define APP_SYSEX
int app_sysex(const uint8_t *p, uint32_t n);

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
