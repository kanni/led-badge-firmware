#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#include <stdint.h>

#define LED_COLS 44
#define LED_ROWS 11
#define BRIGHTNESS_LEVELS 4

// The picture that is being drawn: one word per column, bit 0 is the top
// row. Nothing of it is on the display before disp_show() or disp_queue().
extern uint16_t fb[LED_COLS];

void disp_init(void);
void disp_clear(void);                   // fb only
void disp_set_brightness(uint8_t level); // 0 .. BRIGHTNESS_LEVELS - 1

// Puts fb on the display now
void disp_show(void);

/*
 * The frame clock. It is counted by a timer that runs from the crystal, so
 * that it neither drifts nor depends on what Bluetooth does.
 *
 * disp_start_clock() starts it: the picture that is on the display counts as
 * shown from now, for period_us. Then, again and again: draw the next picture
 * and disp_queue() it. The display interrupt swaps it in at the exact end of
 * the current one and calls on_tick(), from the interrupt.
 */
void disp_start_clock(uint32_t period_us);
void disp_stop_clock(void);
void disp_queue(uint32_t period_us);     // fb is the next picture
void disp_on_tick(void (*cb)(void));
uint32_t disp_take_ticks(void);          // ticks since the last call

// For the console: refreshes and longest wait for the interrupt, in system
// clock cycles, since the last call
void disp_stats(uint32_t *refreshes, uint32_t *max_wait);

#endif
