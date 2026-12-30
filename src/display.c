/*
 * The display: one pair of columns after the other, 250 times a second,
 * every LED at one of 16 levels.
 *
 * A pair of columns has a slot of 182 us. What it does in that slot is
 * worked out once per picture, by scan_build_pair(): a list of port values
 * and how long each one stays. The interrupt only writes them out. There
 * are two such pictures: the one on the display and the one that is being
 * prepared, swapped between two slots.
 *
 * TMR0 times one state at a time and is restarted for each. A state too
 * short for an interrupt of its own is waited out inside the interrupt, on
 * the counter of the same timer. TMR1 runs freely and is the clock for the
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
#define INLINE_MAX  250        // states shorter than this are waited out
#define DARK_MIN    300        // a dark rest shorter than this is skipped
#define STATE_MIN   6          // shortest state, see write_two()
#define FAST_MAX    48         // states shorter than this go through it
#define CLOCK_MASK  0x03FFFFFF // the timers have 26 bits
#define US          (FREQ_SYS / 1000000)

uint16_t fb[LED_COLS];
uint8_t fbl[LED_COLS][(LED_ROWS + 1) / 2];

static scan_state_t tabs[2][SCAN_PAIRS][SCAN_STATES];
static volatile uint8_t front;       // picture on the display
static volatile uint8_t flip_now;    // swap at the next slot
static volatile uint8_t queued;      // swap at the next tick
static volatile uint8_t starving;    // a tick came and nothing was queued

static volatile uint32_t period;     // of the picture on the display, counts
static volatile uint32_t queued_period;
static volatile uint32_t acc;        // counts since the last tick
static volatile uint32_t ticks;
static void (*on_tick)(void);

static volatile uint32_t stat_refreshes, stat_max_wait;

uint8_t disp_discharge;

// Light of the levels 0 to 15, 1024 is all of it: (level / 15) ^ gamma
// for gamma from 1.0, which is evenly spaced, to 4.0. Every level gets at
// least a little more than the one below.
static const uint16_t curves[CURVES][LEVELS] = {
	/* 1.0 */ { 0, 68, 137, 205, 273, 341, 410, 478, 546, 614, 683, 751, 819, 887, 956, 1024 },
	/* 1.2 */ { 0, 40, 91, 148, 210, 274, 341, 410, 482, 555, 629, 706, 783, 862, 943, 1024 },
	/* 1.4 */ { 0, 23, 61, 108, 161, 220, 284, 352, 425, 501, 580, 663, 749, 838, 930, 1024 },
	/* 1.6 */ { 0, 13, 41, 78, 124, 177, 236, 302, 375, 452, 535, 623, 717, 814, 917, 1024 },
	/* 1.8 */ { 0, 8, 27, 57, 95, 142, 197, 260, 330, 408, 494, 586, 685, 791, 904, 1024 },
	/* 2.0 */ { 0, 5, 18, 41, 73, 114, 164, 223, 291, 369, 455, 551, 655, 769, 892, 1024 },
	/* 2.2 */ { 0, 3, 12, 30, 56, 91, 136, 191, 257, 333, 420, 518, 627, 747, 880, 1024 },
	/* 2.4 */ { 0, 2, 8, 22, 43, 73, 114, 164, 227, 301, 387, 486, 599, 726, 868, 1024 },
	/* 2.6 */ { 0, 1, 5, 16, 33, 59, 95, 141, 200, 271, 357, 457, 573, 706, 856, 1024 },
	/* 2.8 */ { 0, 1, 4, 11, 25, 47, 79, 121, 176, 245, 329, 430, 548, 686, 844, 1024 },
	/* 3.0 */ { 0, 1, 2, 8, 19, 38, 66, 104, 155, 221, 303, 404, 524, 667, 833, 1024 },
	/* 3.2 */ { 0, 1, 2, 6, 15, 30, 55, 89, 137, 200, 280, 380, 501, 648, 821, 1024 },
	/* 3.4 */ { 0, 1, 2, 4, 11, 24, 45, 77, 121, 180, 258, 357, 480, 630, 810, 1024 },
	/* 3.6 */ { 0, 1, 2, 3, 9, 20, 38, 66, 107, 163, 238, 335, 459, 612, 799, 1024 },
	/* 3.8 */ { 0, 1, 2, 3, 7, 16, 31, 57, 94, 147, 219, 315, 439, 594, 788, 1024 },
	/* 4.0 */ { 0, 1, 2, 3, 5, 13, 26, 49, 83, 133, 202, 296, 419, 578, 777, 1024 },
};

// In sixteenths, see scan.c. 0xFFFF: lone LEDs are not held back.
static const uint16_t shares[] = { 0xFFFF, 1024, 256, 128, 64, 32, 16, 8, 0 };

static scan_cfg_t cfg = {
	.slot = SLOT_CNT,
	.min_dt = STATE_MIN,
	.share = 16,
	.drive = DRIVE_STRONG,
};

// 10 different levels that are lit: no more than SCAN_STATES has room for.
// The dark ones, where a step is seen best, are all there.
static const uint8_t fewer[LEVELS] = {
	0, 1, 2, 3, 4, 5, 5, 7, 7, 9, 9, 11, 11, 13, 13, 15
};

static void build(const void *px, int levels)
{
	scan_state_t (*t)[SCAN_STATES] = tabs[front ^ 1];
	const uint16_t *mono = px;
	const uint8_t (*nibbles)[(LED_ROWS + 1) / 2] = px;
	uint8_t lv[SCAN_LEDS];

	for (int p = 0; p < SCAN_PAIRS; p++) {
		for (int j = 0; j < SCAN_LEDS; j++) {
			int col = 2 * p + (j & 1), row = j >> 1;
			if (levels)
				lv[j] = fewer[nibbles[col][row >> 1] >> (row & 1 ? 4 : 0) & 15];
			else
				lv[j] = (mono[col] >> row & 1) ? LEVELS - 1 : 0;
		}
		scan_build_pair(p, lv, t[p], &cfg);
	}
}

void disp_init(void)
{
	memcpy(cfg.light, curves[CURVE_DEFAULT], sizeof(cfg.light));
	build(fb, 0);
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
	memset(fbl, 0, sizeof(fbl));
}

// Takes effect with the next picture
void disp_set_brightness(uint8_t level)
{
	if (level >= BRIGHTNESS_LEVELS)
		level = BRIGHTNESS_LEVELS - 1;
	cfg.slot = SLOT_CNT * (level + 1) / BRIGHTNESS_LEVELS;
}

void disp_set_curve(int n)
{
	if (n >= 0 && n < CURVES)
		memcpy(cfg.light, curves[n], sizeof(cfg.light));
}

void disp_set_share(int n)
{
	if (n >= 0 && n < sizeof(shares) / sizeof(shares[0]))
		cfg.share = shares[n];
}

void disp_set_drive(int n)
{
	cfg.drive = n;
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

static const void *shown_px = fb;
static uint8_t shown_levels;

void disp_show_px(const void *px, int levels)
{
	shown_px = px;
	shown_levels = levels;
	queued = 0; // whatever was waiting is out of date
	starving = 0;
	build(px, levels);
	flip_now = 1;
	// The interrupt takes it within one slot
	for (int i = 0; i < 2000 && flip_now; i++)
		DelayUs(1);
}

// After a change of brightness: the same picture again
void disp_refresh(void)
{
	if (!period)
		disp_show_px(shown_px, shown_levels);
}

void disp_queue_px(const void *px, int levels, uint32_t period_us)
{
	build(px, levels);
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

// What the ports hold apart from the LED pins
typedef struct {
	uint32_t dir_a, dir_b, drv_a, drv_b;
} base_t;

__HIGH_CODE
static __attribute__((noinline)) void write_state(const scan_state_t *s,
			const base_t *base)
{
	uint32_t a = s->dir_a & ~SCAN_STRONG, b = s->dir_b;
	if (s->dir_a & SCAN_STRONG) {
		R32_PA_PD_DRV = base->drv_a | a;
		R32_PB_PD_DRV = base->drv_b | b;
	} else {
		R32_PA_PD_DRV = base->drv_a;
		R32_PB_PD_DRV = base->drv_b;
	}
	R32_PA_DIR = base->dir_a | a;
	R32_PB_DIR = base->dir_b | b;
}

/*
 * For the shortest states, of a few counts: writes state s and, spins
 * loops later, the state after it. Everything is worked out before the first
 * write, so that nothing but the loop lies between the two.
 * Both must drive their pins alike, which states this short do: the darkest
 * LEDs of a pair go off and the rest stays as it is.
 */
__HIGH_CODE
static __attribute__((noinline)) void write_two(const scan_state_t *s,
			const base_t *base, uint32_t spins)
{
	uint32_t a0 = base->dir_a | (s[0].dir_a & ~SCAN_STRONG);
	uint32_t b0 = base->dir_b | s[0].dir_b;
	uint32_t a1 = base->dir_a | (s[1].dir_a & ~SCAN_STRONG);
	uint32_t b1 = base->dir_b | s[1].dir_b;
	uint32_t da = base->drv_a, db = base->drv_b;
	if (s[0].dir_a & SCAN_STRONG) {
		da |= s[0].dir_a & ~SCAN_STRONG;
		db |= s[0].dir_b;
	}
	volatile uint32_t *pa = &R32_PA_DIR, *pb = &R32_PB_DIR;

	R32_PA_PD_DRV = da;
	R32_PB_PD_DRV = db;
	*pa = a0;
	*pb = b0;
	while (spins--)
		__asm__ volatile("nop");
	*pa = a1;
	*pb = b1;
	// The pins that went off must not keep a pull-down
	if (s[1].dir_a & SCAN_STRONG) {
		R32_PA_PD_DRV = base->drv_a | (s[1].dir_a & ~SCAN_STRONG);
		R32_PB_PD_DRV = base->drv_b | s[1].dir_b;
	} else {
		R32_PA_PD_DRV = base->drv_a;
		R32_PB_PD_DRV = base->drv_b;
	}
}

// One spin of write_two() takes about this many counts, and the two writes
// are this far apart without any
#define SPIN_CNT    5
#define SPIN_BASE   6

static volatile uint32_t irq_cycles;

uint32_t disp_irq_cycles(void)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	uint32_t n = irq_cycles;
	irq_cycles = 0;
	PFIC_EnableIRQ(TMR0_IRQn);
	return n;
}

__HIGH_CODE
static void scan(void);

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
	uint32_t t = R32_TMR1_COUNT;
	scan();
	irq_cycles += (R32_TMR1_COUNT - t) & CLOCK_MASK;
}

__HIGH_CODE
static void scan(void)
{
	static uint8_t pair;            // pair of columns of this slot
	static const scan_state_t *st;  // state the ports are in, NULL: dark
	static uint32_t used;           // counts of this slot that are over
	static uint32_t lag;            // from the timer to the port write
	static uint32_t last_time;

	uint32_t wait = R32_TMR0_COUNT; // how late this interrupt is
	uint32_t start = 0;             // when the ports were written
	base_t base = {
		R32_PA_DIR & ~scan_mask_a, R32_PB_DIR & ~scan_mask_b,
		R32_PA_PD_DRV & ~scan_mask_a, R32_PB_PD_DRV & ~scan_mask_b,
	};

	restart_timer(CLOCK_MASK);

	int written = 0;    // the ports are in state st already
	int by_timer = 0;   // st is the first state after one the timer ended
	if (st) {
		// The state that was timed by the interrupt is over
		used += st->dt;
		st++;
		by_timer = 1;
	}

	for (;;) {
		if (!st) {
			// A new slot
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

			st = tabs[front][pair];
			used = 0;
			written = 0;
			if (st->dt) {
				// The pin of this pair goes high. The first state
				// then makes it an output and puts the LEDs on.
				uint32_t out_a = R32_PA_OUT & ~scan_mask_a;
				uint32_t out_b = R32_PB_OUT & ~scan_mask_b;
				if (disp_discharge) {
					// What is left on the lines of the pair before
					R32_PA_OUT = out_a;
					R32_PB_OUT = out_b;
					R32_PA_DIR = base.dir_a | scan_mask_a;
					R32_PB_DIR = base.dir_b | scan_mask_b;
					R32_PA_DIR = base.dir_a;
					R32_PB_DIR = base.dir_b;
				}
				R32_PA_OUT = out_a | scan_high_a[pair];
				R32_PB_OUT = out_b | scan_high_b[pair];
			}
		}

		while (st->dt) {
			uint32_t dt = st->dt;

			if (!written && dt < FAST_MAX) {
				// Too short even for the counter: written
				// together with the state after it
				write_two(st, &base, dt > SPIN_BASE ?
						(dt - SPIN_BASE) / SPIN_CNT : 0);
				start = R32_TMR0_COUNT;
				used += dt;
				st++;
				written = 1;
				by_timer = 0;
				continue;
			}
			if (!written) {
				write_state(st, &base);
				start = R32_TMR0_COUNT;
				if (by_timer)
					lag = wait + start;
				written = 1;
				by_timer = 0;
			}
			if (dt >= INLINE_MAX)
				break; // long enough for an interrupt of its own

			// Waited out here, on the counter
			start += dt;
			while (R32_TMR0_COUNT < start)
				;
			used += dt;
			st++;
			written = 0;
		}

		if (st->dt) {
			// The next interrupt ends this state. It writes the
			// ports lag counts after the timer has run out.
			uint32_t rest = st->dt - (lag < st->dt - 60 ? lag : st->dt - 60);
			uint32_t gone = R32_TMR0_COUNT - start;
			restart_timer(rest > gone + 40 ? rest - gone : 40);
			return;
		}

		// All LEDs of the pair are off: dark for the rest of the slot
		R32_PA_DIR = base.dir_a;
		R32_PB_DIR = base.dir_b;
		R32_PA_PD_DRV = base.drv_a;
		R32_PB_PD_DRV = base.drv_b;
		st = NULL;
		if (++pair >= SCAN_PAIRS) {
			pair = 0;
			stat_refreshes++;
		}
		if (used + DARK_MIN < SLOT_CNT) {
			restart_timer(SLOT_CNT - used);
			return;
		}
		wait = 0;
	}
}
