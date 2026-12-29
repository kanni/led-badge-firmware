/*
 * The display: one pair of columns after the other, 250 times a second.
 *
 * A picture is turned into port values once, by scan_build(). The interrupt
 * only writes them out. There are two sets of values: the one on the display
 * and the one that is being prepared, swapped between two pairs of columns.
 *
 * TMR0 times one phase at a time and is restarted in every interrupt: a pair
 * is lit for a share of its slot that depends on the brightness, and dark
 * for the rest. TMR1 runs freely and is the clock for the animations.
 *
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include <string.h>
#include "hw.h"
#include "display.h"
#include "scan.h"

#define REFRESH_HZ  250
#define SLOT_CNT    (FREQ_SYS / (REFRESH_HZ * SCAN_PAIRS)) // timer counts
#define CLOCK_MASK  0x03FFFFFF // the timers have 26 bits
#define US          (FREQ_SYS / 1000000)

uint16_t fb[LED_COLS];

static scan_slot_t tabs[2][SCAN_PAIRS];
static volatile uint8_t front;       // set of values on the display
static volatile uint8_t flip_now;    // swap at the next pair
static volatile uint8_t queued;      // swap at the next tick
static volatile uint8_t starving;    // a tick came and nothing was queued
static volatile uint32_t on_cnt = SLOT_CNT;

static volatile uint32_t period;     // of the picture on the display, counts
static volatile uint32_t queued_period;
static volatile uint32_t acc;        // counts since the last tick
static volatile uint32_t ticks;
static void (*on_tick)(void);

static volatile uint32_t stat_refreshes, stat_max_wait;

void disp_init(void)
{
	scan_build(fb, tabs[0]);

	R32_TMR1_CNT_END = CLOCK_MASK;
	R8_TMR1_CTRL_MOD = RB_TMR_ALL_CLEAR;
	R8_TMR1_CTRL_MOD = RB_TMR_COUNT_EN;

	TMR0_TimerInit(SLOT_CNT);
	TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
	PFIC_EnableIRQ(TMR0_IRQn);
}

void disp_clear(void)
{
	memset(fb, 0, sizeof(fb));
}

void disp_set_brightness(uint8_t level)
{
	if (level >= BRIGHTNESS_LEVELS)
		level = BRIGHTNESS_LEVELS - 1;
	on_cnt = SLOT_CNT * (level + 1) / BRIGHTNESS_LEVELS;
}

void disp_on_tick(void (*cb)(void))
{
	on_tick = cb;
}

void disp_stop_clock(void)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	period = 0;
	queued = 0;
	starving = 0;
	ticks = 0;
	PFIC_EnableIRQ(TMR0_IRQn);
}

void disp_start_clock(uint32_t period_us)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	period = period_us * US;
	acc = 0;
	ticks = 0;
	queued = 0;
	starving = 0;
	PFIC_EnableIRQ(TMR0_IRQn);
}

void disp_show(void)
{
	queued = 0; // whatever was waiting is out of date
	starving = 0;
	scan_build(fb, tabs[front ^ 1]);
	flip_now = 1;
	// The interrupt takes it within one slot
	for (int i = 0; i < 2000 && flip_now; i++)
		DelayUs(1);
}

void disp_queue(uint32_t period_us)
{
	scan_build(fb, tabs[front ^ 1]);
	queued_period = period_us * US;
	queued = 1;
}

uint32_t disp_take_ticks(void)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	uint32_t n = ticks;
	ticks = 0;
	PFIC_EnableIRQ(TMR0_IRQn);
	return n;
}

void disp_stats(uint32_t *refreshes, uint32_t *max_wait)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	*refreshes = stat_refreshes;
	*max_wait = stat_max_wait;
	stat_refreshes = 0;
	stat_max_wait = 0;
	PFIC_EnableIRQ(TMR0_IRQn);
}

__HIGH_CODE
static void restart_timer(uint32_t cnt)
{
	R8_TMR0_CTRL_MOD = RB_TMR_ALL_CLEAR;
	R32_TMR0_CNT_END = cnt;
	R8_TMR0_CTRL_MOD = RB_TMR_COUNT_EN;
	R8_TMR0_INT_FLAG = RB_TMR_IF_CYC_END;
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
	static uint8_t pair, lit;
	static uint32_t last_time;

	uint32_t wait = R32_TMR0_COUNT; // how late this interrupt is
	uint32_t on = on_cnt;

	// End of the lit part of a slot: dark for the rest of it
	if (lit && on < SLOT_CNT) {
		restart_timer(SLOT_CNT - on);
		R32_PA_DIR &= ~scan_mask_a;
		R32_PB_DIR &= ~scan_mask_b;
		lit = 0;
		return;
	}
	restart_timer(on);
	lit = 1;
	if (wait > stat_max_wait)
		stat_max_wait = wait;

	// The frame clock
	uint32_t now = R32_TMR1_COUNT;
	uint32_t p = period;
	if (p) {
		acc += (now - last_time) & CLOCK_MASK;
		if (acc >= p) {
			acc -= p;
			ticks++;
			if (queued)
				flip_now = 2;
			else
				starving = 1;
			if (on_tick)
				on_tick();
		} else if (starving && queued) {
			flip_now = 2; // late, but as soon as it is there
		}
	}
	last_time = now;

	if (flip_now) {
		if (flip_now == 2) {
			period = queued_period;
			queued = 0;
			starving = 0;
		}
		front ^= 1;
		flip_now = 0;
	}

	// Next pair of columns. All LED pins are released first, so that
	// nothing of the pair before shows in this one.
	const scan_slot_t *s = &tabs[front][pair];
	uint32_t dir_a = R32_PA_DIR & ~scan_mask_a;
	uint32_t dir_b = R32_PB_DIR & ~scan_mask_b;
	R32_PA_DIR = dir_a;
	R32_PB_DIR = dir_b;
	R32_PA_OUT = (R32_PA_OUT & ~scan_mask_a) | scan_high_a[pair];
	R32_PB_OUT = (R32_PB_OUT & ~scan_mask_b) | scan_high_b[pair];
	R32_PA_PD_DRV = (R32_PA_PD_DRV & ~scan_mask_a) | (s->dir_a & s->strong);
	R32_PB_PD_DRV = (R32_PB_PD_DRV & ~scan_mask_b) | (s->dir_b & s->strong);
	R32_PA_DIR = dir_a | s->dir_a;
	R32_PB_DIR = dir_b | s->dir_b;

	if (++pair >= SCAN_PAIRS) {
		pair = 0;
		stat_refreshes++;
	}
}
