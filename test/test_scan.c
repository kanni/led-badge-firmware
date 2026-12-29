/*
 * Tests scan_build_pair().
 *
 * Pictures that are on or off are compared with the LED driver of the
 * FOSSASIA firmware (test/ref/leddrv.c, built with LED_T_PB6, as for this
 * board): for every pair of columns both must put the same on the LED pins.
 *
 * Pictures with levels are checked against what the states must add up to.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ref/leddrv.h"
#include "../src/scan.h"

uint8_t fake_pa[0x20], fake_pb[0x20];

#define FAIL(...) do { printf("FAIL " __VA_ARGS__); printf("\n"); exit(1); } while (0)

static scan_cfg_t cfg = {
	.slot = 10909, .min_dt = 1, .share = 0xFFFF, .drive = DRIVE_BY_COUNT,
	.light = { 0, 5, 18, 41, 73, 114, 164, 223, 291, 369, 455, 551, 655,
				769, 892, 1024 },
};

static uint32_t reg(uint8_t *port, int offs)
{
	uint32_t v;
	memcpy(&v, port + offs, 4);
	return v;
}

static void pair_levels(const uint16_t *cols, int p, uint8_t *levels)
{
	for (int j = 0; j < SCAN_LEDS; j++)
		levels[j] = (cols[2 * p + (j & 1)] >> (j >> 1) & 1) ? 15 : 0;
}

static void check_mono(const uint16_t *cols, const char *what)
{
	for (int p = 0; p < SCAN_PAIRS; p++) {
		uint8_t levels[SCAN_LEDS];
		scan_state_t st[SCAN_STATES];
		pair_levels(cols, p, levels);
		scan_build_pair(p, levels, st, &cfg);

		// Other pins must be left alone by the driver; the test fills
		// them with a pattern and looks only at the LED pins
		led_write2dcol(p, cols[2 * p], cols[2 * p + 1]);
		uint32_t dir_a = reg(fake_pa, GPIO_DIR) & scan_mask_a;
		uint32_t dir_b = reg(fake_pb, GPIO_DIR) & scan_mask_b;
		uint32_t want[6] = {
			dir_a, dir_b,
			reg(fake_pa, GPIO_OUT) & dir_a,
			reg(fake_pb, GPIO_OUT) & dir_b,
			reg(fake_pa, GPIO_PD_DRV) & scan_mask_a,
			reg(fake_pb, GPIO_PD_DRV) & scan_mask_b,
		};
		int dark = !cols[2 * p] && !cols[2 * p + 1];
		if (dark) {
			// The FOSSASIA driver drives the pin of the pair high
			// with nothing to light; here the list is just empty
			if (st[0].dt != 0)
				FAIL("%s, pair %d: dark but not empty", what, p);
			continue;
		}
		uint32_t strong = st[0].dir_a & SCAN_STRONG ? 0xFFFFFFFF : 0;
		uint32_t a = st[0].dir_a & ~SCAN_STRONG;
		uint32_t got[6] = {
			a, st[0].dir_b,
			scan_high_a[p], scan_high_b[p],
			a & strong, st[0].dir_b & strong,
		};
		if (memcmp(want, got, sizeof(want)) || st[0].dt != cfg.slot
					|| st[1].dt != 0) {
			printf("FAIL %s, pair %d\n", what, p);
			for (int i = 0; i < 6; i++)
				printf("  %08x want %08x\n", got[i], want[i]);
			exit(1);
		}
	}
}

static int popcount(uint32_t v)
{
	int n = 0;
	for (; v; v &= v - 1)
		n++;
	return n;
}

// The light every LED of a pair gets, by the model of scan.c, must be the
// light of its level, whatever the other LEDs of the pair show
static void check_levels(int p, const uint8_t *levels, const char *what)
{
	scan_state_t st[SCAN_STATES + 1];
	memset(st, 0xEE, sizeof(st));
	scan_build_pair(p, levels, st, &cfg);

	double got[SCAN_LEDS] = { 0 };
	uint32_t total = 0;
	int n;
	for (n = 0; st[n].dt; n++) {
		if (n >= SCAN_STATES - 1)
			FAIL("%s: too many states", what);
		uint32_t a = (st[n].dir_a & ~SCAN_STRONG) & ~scan_high_a[p];
		uint32_t b = st[n].dir_b & ~scan_high_b[p];
		if ((a & ~scan_mask_a) || (b & ~scan_mask_b))
			FAIL("%s: pin that is not an LED", what);
		if (!(st[n].dir_a & scan_high_a[p]) && !(st[n].dir_b & scan_high_b[p]))
			FAIL("%s: pair not driven", what);
		int lit = popcount(a) + popcount(b);
		if (!lit)
			FAIL("%s: state without LEDs", what);
		total += st[n].dt;

		// Which LEDs are on, by lighting each alone and comparing pins
		for (int j = 0; j < SCAN_LEDS; j++) {
			uint8_t one[SCAN_LEDS] = { 0 };
			scan_state_t s1[SCAN_STATES];
			one[j] = 15;
			scan_build_pair(p, one, s1, &cfg);
			uint32_t ja = (s1[0].dir_a & ~SCAN_STRONG) & ~scan_high_a[p];
			uint32_t jb = s1[0].dir_b & ~scan_high_b[p];
			if ((a & ja) || (b & jb)) {
				double time = st[n].dt;
				if (cfg.share != 0xFFFF)
					time = time * (SCAN_LEDS * 16 + cfg.share)
							/ (lit * 16 + cfg.share);
				got[j] += time;
			}
		}
	}
	if (st[n].dir_a || st[n].dir_b)
		FAIL("%s: the end is not dark", what);
	if (st[SCAN_STATES].dt != 0xEEEE)
		FAIL("%s: wrote past the list", what);
	if (total > cfg.slot)
		FAIL("%s: longer than the slot, %u", what, total);

	for (int j = 0; j < SCAN_LEDS; j++) {
		double want = (double)cfg.light[levels[j]] * cfg.slot / 1024;
		// Rounding down once per state, at most 15 of them, each
		// magnified by at most 23 / 2
		if (got[j] > want + 1 || got[j] < want - 15 * 12)
			FAIL("%s: pair %d LED %d level %d: %.1f, want %.1f",
						what, p, j, levels[j], got[j], want);
	}
}

int main(void)
{
	uint16_t cols[44];
	led_init();

	memset(cols, 0, sizeof(cols));
	check_mono(cols, "dark");
	for (int i = 0; i < 44; i++) cols[i] = 0x7FF;
	check_mono(cols, "all on");

	// Every LED on its own
	for (int c = 0; c < 44; c++)
		for (int r = 0; r < 11; r++) {
			memset(cols, 0, sizeof(cols));
			cols[c] = 1 << r;
			check_mono(cols, "single LED");
		}

	srand(1);
	for (int n = 0; n < 20000; n++) {
		int density = rand() % 12;
		for (int i = 0; i < 44; i++) {
			cols[i] = 0;
			for (int r = 0; r < 11; r++)
				if (rand() % 12 < density)
					cols[i] |= 1 << r;
		}
		// Pins that are not LEDs, in any state
		for (int i = 0; i < 4; i++) {
			fake_pa[GPIO_DIR + i] = (fake_pa[GPIO_DIR + i] & (scan_mask_a >> 8 * i)) | (rand() & ~(scan_mask_a >> 8 * i));
			fake_pb[GPIO_DIR + i] = (fake_pb[GPIO_DIR + i] & (scan_mask_b >> 8 * i)) | (rand() & ~(scan_mask_b >> 8 * i));
		}
		check_mono(cols, "random");
	}

	// The masks are the pins themselves
	uint32_t a = 0, b = 0;
	for (int p = 0; p < SCAN_PAIRS; p++) {
		a |= scan_high_a[p];
		b |= scan_high_b[p];
	}
	if (a != scan_mask_a || (b | (1u << 19)) != scan_mask_b)
		FAIL("masks");
	if (scan_mask_a & SCAN_STRONG)
		FAIL("the flag is an LED pin");

	// Levels, with and without evening out
	static const uint16_t shares[] = { 0xFFFF, 16, 64, 4, 0 };
	for (int s = 0; s < 5; s++) {
		cfg.share = shares[s];
		for (int n = 0; n < 20000; n++) {
			uint8_t levels[SCAN_LEDS];
			int kind = rand() % 4;
			for (int j = 0; j < SCAN_LEDS; j++)
				levels[j] = kind == 0 ? rand() % 16
					: kind == 1 ? (rand() % 3 ? 0 : rand() % 16)
					: kind == 2 ? j * 16 / SCAN_LEDS
					: (rand() % 2) * 15;
			check_levels(rand() % SCAN_PAIRS, levels, "levels");
		}
	}

	printf("ok\n");
	return 0;
}
