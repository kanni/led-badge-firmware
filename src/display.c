/*
 * The display: one pair of columns after the other, 250 times a second,
 * every LED at one of 16 levels.
 *
 * A pair of columns has a slot of 182 us. The slot is cut into 6 slices that
 * are 1, 2, 4, 8, 16 and 32 units long, 63 units in all. A level is a number
 * of units, looked up in a curve, and an LED is lit in the slices whose bit
 * is set in that number. The unit is a 63rd of the slot at full brightness
 * and shorter below that; the rest of the slot is dark.
 *
 * A picture is turned into port values once, by scan_build(): one set per
 * slice. The interrupt only writes them out. There are two such pictures:
 * the one on the display and the one that is being prepared, swapped between
 * two slots.
 *
 * TMR0 times one slice at a time and is restarted in every interrupt. A
 * slice too short for that is waited out inside the interrupt, on the
 * counter of the same timer. TMR1 runs freely and is the clock for the
 * animations.
 *
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include <string.h>
#include "hw.h"
#include "display.h"
#include "scan.h"

#define REFRESH_HZ  250
#define SLOT_CNT    (FREQ_SYS / (REFRESH_HZ * SCAN_PAIRS)) // timer counts
#define UNITS       ((1 << PLANES) - 1)
#define INLINE_MAX  1000       // slices shorter than this are waited out
#define UNIT_MIN    60         // the port write itself takes about this long
#define DARK_MIN    300        // a dark rest shorter than this is skipped
#define CLOCK_MASK  0x03FFFFFF // the timers have 26 bits
#define US          (FREQ_SYS / 1000000)

uint16_t fb[LED_COLS];
uint16_t fbp[PLANES][LED_COLS];

static scan_slot_t tabs[2][PLANES][SCAN_PAIRS];
static volatile uint8_t front;       // picture on the display
static volatile uint8_t flip_now;    // swap at the next slot
static volatile uint8_t queued;      // swap at the next tick
static volatile uint8_t starving;    // a tick came and nothing was queued
static volatile uint32_t unit = SLOT_CNT / UNITS;

static volatile uint32_t period;     // of the picture on the display, counts
static volatile uint32_t queued_period;
static volatile uint32_t acc;        // counts since the last tick
static volatile uint32_t ticks;
static void (*on_tick)(void);

static volatile uint32_t stat_refreshes, stat_max_wait;

uint8_t disp_discharge;

// Units of 63 for the levels 0 to 15
static const uint8_t curves[CURVES][LEVELS] = {
	// evenly spaced
	{ 0, 4, 8, 13, 17, 21, 25, 29, 34, 38, 42, 46, 50, 55, 59, 63 },
	// (level / 15) ^ 1.5
	{ 0, 1, 3, 6, 9, 12, 16, 20, 25, 29, 34, 40, 45, 51, 57, 63 },
	// (level / 15) ^ 2, the lowest ones pulled apart
	{ 0, 1, 2, 3, 5, 7, 10, 14, 18, 23, 28, 34, 40, 47, 55, 63 },
	// (level / 15) ^ 2.5, the lowest ones pulled apart
	{ 0, 1, 2, 3, 4, 5, 7, 9, 13, 18, 23, 29, 36, 44, 53, 63 },
};
static const uint8_t *curve = curves[0];

void disp_set_curve(int n)
{
	if (n >= 0 && n < CURVES)
		curve = curves[n];
}

void disp_set_px(int col, int row, int level)
{
	int units = curve[level & (LEVELS - 1)];
	for (int k = 0; k < PLANES; k++) {
		if (units >> k & 1)
			fbp[k][col] |= 1 << row;
		else
			fbp[k][col] &= ~(1 << row);
	}
}

static void build(int levels)
{
	scan_slot_t (*t)[SCAN_PAIRS] = tabs[front ^ 1];
	if (levels) {
		for (int k = 0; k < PLANES; k++)
			scan_build(fbp[k], t[k]);
	} else {
		scan_build(fb, t[0]);
		for (int k = 1; k < PLANES; k++)
			memcpy(t[k], t[0], sizeof(t[0]));
	}
}

void disp_init(void)
{
	build(0);
	front ^= 1;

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
	memset(fbp, 0, sizeof(fbp));
}

void disp_set_brightness(uint8_t level)
{
	if (level >= BRIGHTNESS_LEVELS)
		level = BRIGHTNESS_LEVELS - 1;
	uint32_t u = SLOT_CNT * (level + 1) / BRIGHTNESS_LEVELS / UNITS;
	unit = u < UNIT_MIN ? UNIT_MIN : u;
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

static void show(int levels)
{
	queued = 0; // whatever was waiting is out of date
	starving = 0;
	build(levels);
	flip_now = 1;
	// The interrupt takes it within one slot
	for (int i = 0; i < 2000 && flip_now; i++)
		DelayUs(1);
}

void disp_show(void)
{
	show(0);
}

void disp_show_levels(void)
{
	show(1);
}

void disp_queue(uint32_t period_us)
{
	build(0);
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

void disp_pause(void)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	R32_PA_DIR &= ~scan_mask_a;
	R32_PB_DIR &= ~scan_mask_b;
}

void disp_resume(void)
{
	PFIC_EnableIRQ(TMR0_IRQn);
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

// The pair is already lit: only which LEDs of it, and how strongly
__HIGH_CODE
static __attribute__((noinline)) void write_slice(
			const scan_slot_t *s, uint32_t dir_a, uint32_t dir_b)
{
	R32_PA_PD_DRV = (R32_PA_PD_DRV & ~scan_mask_a) | (s->dir_a & s->strong);
	R32_PB_PD_DRV = (R32_PB_PD_DRV & ~scan_mask_b) | (s->dir_b & s->strong);
	R32_PA_DIR = dir_a | s->dir_a;
	R32_PB_DIR = dir_b | s->dir_b;
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
	static uint8_t pair;   // pair of columns that is lit
	static uint8_t slice;  // slice that starts with the next interrupt:
	                       // 0 a new slot, PLANES the dark rest
	static uint32_t lag;   // from the timer to the port write, in counts
	static uint32_t last_time;

	uint32_t wait = R32_TMR0_COUNT; // how late this interrupt is
	uint32_t u = unit;
	uint32_t dir_a = R32_PA_DIR & ~scan_mask_a;
	uint32_t dir_b = R32_PB_DIR & ~scan_mask_b;

	if (slice == PLANES) {
		// The last slice is over
		uint32_t dark = SLOT_CNT - UNITS * u;
		slice = 0;
		if (++pair >= SCAN_PAIRS) {
			pair = 0;
			stat_refreshes++;
		}
		if (dark >= DARK_MIN) {
			restart_timer(dark);
			R32_PA_DIR = dir_a;
			R32_PB_DIR = dir_b;
			return;
		}
	} else if (slice) {
		// A slice long enough to be timed by the interrupt
		restart_timer(u << slice);
		write_slice(&tabs[front][slice][pair], dir_a, dir_b);
		lag = wait + R32_TMR0_COUNT;
		slice++;
		return;
	}

	// A new slot
	restart_timer(CLOCK_MASK);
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

	// All LED pins are released first, so that nothing of the pair
	// before shows in this one. Then the pin of this pair goes high.
	scan_slot_t (*t)[SCAN_PAIRS] = tabs[front];
	uint32_t out_a = R32_PA_OUT & ~scan_mask_a;
	uint32_t out_b = R32_PB_OUT & ~scan_mask_b;
	R32_PA_DIR = dir_a;
	R32_PB_DIR = dir_b;
	if (disp_discharge) {
		// The line of the pair before is still charged, and would
		// light its LEDs for a moment through the pins that go low now
		R32_PA_OUT = out_a;
		R32_PB_OUT = out_b;
		R32_PA_DIR = dir_a | scan_mask_a;
		R32_PB_DIR = dir_b | scan_mask_b;
		R32_PA_DIR = dir_a;
		R32_PB_DIR = dir_b;
	}
	R32_PA_OUT = out_a | scan_high_a[pair];
	R32_PB_OUT = out_b | scan_high_b[pair];
	write_slice(&t[0][pair], dir_a, dir_b);
	uint32_t start = R32_TMR0_COUNT;

	// Slices that are too short for an interrupt of their own
	int k = 0;
	while (k < PLANES - 1 && (u << k) < INLINE_MAX) {
		start += u << k;
		while (R32_TMR0_COUNT < start)
			;
		k++;
		write_slice(&t[k][pair], dir_a, dir_b);
	}

	// Slice k is lit since start. The next interrupt ends it, and writes
	// the ports lag counts after the timer has run out.
	uint32_t rest = (u << k) - lag;
	uint32_t gone = R32_TMR0_COUNT - start;
	restart_timer(rest > gone + 50 ? rest - gone : 50);
	slice = k + 1;
}
