#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#include <stdint.h>

#define LED_COLS 44
#define LED_ROWS 11
#define BRIGHTNESS_LEVELS 4
#define PLANES 6 // slices of a slot: 1, 2, 4, 8, 16 and 32 units long
#define LEVELS 16

// The picture that is being drawn. Nothing of it is on the display before
// disp_show() or disp_queue().
// fb: on or off. One word per column, bit 0 is the top row.
// fbp: 16 levels, through disp_set_px(). Plane k says for every LED
//      whether it is lit in slice k.
extern uint16_t fb[LED_COLS];
extern uint16_t fbp[PLANES][LED_COLS];

void disp_init(void);
void disp_clear(void);                   // fb and fbp
void disp_set_brightness(uint8_t level); // 0 .. BRIGHTNESS_LEVELS - 1
void disp_set_px(int col, int row, int level); // level 0 .. 15

// How many of the 63 units of a slot an LED of each level is lit.
// 0: evenly spaced, 1 .. : curves that look more even to the eye
#define CURVES 4
void disp_set_curve(int n);
extern uint8_t disp_discharge; // 1: pull all LED pins low between two pairs

// Puts the picture on the display now
void disp_show(void);        // fb
void disp_show_levels(void); // fbp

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

// Dark and no display interrupt, for the time the flash is written: the
// interrupt would be held up, and a pair of columns would stay lit.
void disp_pause(void);
void disp_resume(void);

// For the console: refreshes and longest wait for the interrupt, in system
// clock cycles, since the last call
void disp_stats(uint32_t *refreshes, uint32_t *max_wait);

#endif
