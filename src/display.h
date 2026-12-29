#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#include <stdint.h>
#include "leddrv.h"

// One word per column, bit 0 is the top row
extern volatile uint16_t fb[LED_COLS];

void disp_init(void);
void disp_clear(void);
void disp_set_brightness(uint8_t level); // 0 .. BRIGHTNESS_LEVELS - 1

/*
 * The frame clock. It runs on the timer of the display, which is driven by
 * the crystal, so that it neither drifts nor depends on what Bluetooth does.
 * Every period_us microseconds a tick is added and on_tick() is called from
 * the interrupt. Changing the period keeps the phase; restart sets it to 0.
 */
void disp_frame_clock(uint32_t period_us, int restart); // 0 stops it
void disp_on_tick(void (*cb)(void));
uint32_t disp_take_ticks(void); // ticks since the last call

#endif
