/* SPDX-License-Identifier: GPL-3.0-only */
/* tools/chip_rules.sh: the app on the fake FM-1 (tests/fake_fm1.h), compiled for a 32-bit target without an FPU,
 * so that a float or a 64-bit division shows as a runtime call. Only the platform's wiring is left out. */
enum { BTN_OCT_DOWN = 0, BTN_OCT_UP = 1, BTN_FX = 2, BTN_SEL = 3, BTN_ENV = 4, BTN_LFO = 5, BTN_EDIT = 6,
       BTN_GLO = 7, BTN_HOME = 8, BTN_SAVE = 9, BTN_ARP = 10, BTN_SEQ = 11, BTN_PLAY = 12, BTN_REC = 13 };
enum { ENC_SELECT = 0, ENC_ALGORITHM = 1, ENC_KNOB1 = 2, ENC_KNOB2 = 3, ENC_KNOB3 = 4, ENC_KNOB4 = 5, ENC_PRESETS = 6 };
#define KEY_LED(k) (14u + (k))
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#include "../tests/fake_fm1.h"
static void midi_send(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; }
static void platform_poll(void) {}
#include "../firmware/src/drive.c"
void rules_entry(void) { app_init(); for (;;) { platform_poll(); app_loop(); } }
void rules_audio(int32_t *o, uint32_t n) { app_audio(o, n); }
