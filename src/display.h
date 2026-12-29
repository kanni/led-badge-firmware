#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#include <stdint.h>

#define LED_COLS 44
#define LED_ROWS 11
#define BRIGHTNESS_LEVELS 4
#define LEVELS 16

// The picture that is being drawn. Nothing of it is on the display before
// disp_show() or disp_queue().
// fb:  on or off. One word per column, bit 0 is the top row.
// fbl: 16 levels, 4 bits per LED. Use disp_set_px().
extern uint16_t fb[LED_COLS];
extern uint8_t fbl[LED_COLS][(LED_ROWS + 1) / 2];

void disp_init(void);
void disp_clear(void);                   // fb and fbl
void disp_set_brightness(uint8_t level); // 0 .. BRIGHTNESS_LEVELS - 1
static inline void disp_set_px(int col, int row, int level)
{
	uint8_t *b = &fbl[col][row >> 1];
	*b = row & 1 ? (*b & 0x0F) | level << 4 : (*b & 0xF0) | level;
}

// Puts a picture on the display now. It may be fb or fbl, or lie in flash
// in the same form: levels says which of the two.
void disp_show_px(const void *px, int levels);
static inline void disp_show(void) { disp_show_px(fb, 0); }
static inline void disp_show_levels(void) { disp_show_px(fbl, 1); }
void disp_refresh(void);     // what was shown last, with the current settings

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
void disp_queue_px(const void *px, int levels, uint32_t period_us);
void disp_on_tick(void (*cb)(void));
uint32_t disp_take_ticks(void);          // ticks since the last call

// Dark and no display interrupt, for the time the flash is written: the
// interrupt would be held up, and a pair of columns would stay lit.
void disp_pause(void);
void disp_resume(void);

// For trying things out from the console
#define CURVES 16
#define CURVE_DEFAULT 8          // gamma 2.6
void disp_set_curve(int n);      // gamma 1.0 + 0.2 n
void disp_set_share(int n);      // 0 .. 8: how much lone LEDs are held back
void disp_set_drive(int n);      // DRIVE_... of scan.h
extern uint8_t disp_discharge;   // 1: pull all LED pins low between pairs

// Refreshes and longest wait for the interrupt, in system clock cycles,
// since the last call
void disp_stats(uint32_t *refreshes, uint32_t *max_wait);
uint32_t disp_irq_cycles(void); // spent in the interrupt since the last call

#endif
