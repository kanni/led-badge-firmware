/*
 * Turns a picture into what the display interrupt writes to the ports, so
 * that the interrupt itself has nothing to work out.
 *
 * The matrix is charlieplexed on 23 pins, A to W. Pin number p, driven high,
 * feeds the columns 2p and 2p + 1. Their 22 LEDs go to the other 22 pins in
 * the order of the pins: the first of them to row 0 of column 2p, the second
 * to row 0 of column 2p + 1, the third to row 1 of column 2p and so on. An
 * LED is lit by driving its pin low. On the board the first LEDs of column 0
 * and of column 1 are swapped.
 *
 * There are no resistors. The current of all LEDs of a pair comes through
 * the one pin that feeds it, so the more of them are lit, the less each one
 * gets: on the badge a lone LED is many times brighter than one of 22.
 *
 * Levels of brightness therefore work like this. All LEDs of a pair go on
 * together at the start of its slot. Each one goes off when it has given
 * its light, the darkest first. While n LEDs are lit, the time that is
 * needed for a certain amount of light is taken as proportional to
 * n + share: with the share at 1 (16 sixteenths) an LED on its own gets a
 * twelfth of the time of one among 22, and both end up equally bright.
 * A larger share evens out less.
 *
 * Pin order taken from the FOSSASIA Badge Magic firmware (leddrv.c),
 * Apache-2.0. The test in test/test_scan.c compares the two.
 */
#include "scan.h"

#define PA(n) (n)
#define PB(n) (32 + (n))
#define LED_PINS 23

// Pin T is the one LED pin that differs between the boards, see src/hw.h
#ifdef BOARD_MICRO_USB
#define PIN_T PB(23)
#else
#define PIN_T PB(6)
#endif

static const uint8_t pins[LED_PINS] = {
	PA(15), PB(18), PB(0),  PB(7),  PA(12), PA(10), PA(11), PB(9),  // A - H
	PB(8),  PB(15), PB(14), PB(13), PB(12), PB(5),  PA(4),  PB(3),  // I - P
	PB(4),  PB(2),  PB(1),  PIN_T,  PB(21), PB(20), PB(19),         // Q - W
};

#define BIT_A(p) ((p) < 32 ? 1u << (p) : 0)
#define BIT_B(p) ((p) < 32 ? 0 : 1u << ((p) - 32))

const uint32_t scan_mask_a = BIT_A(PA(15)) | BIT_A(PA(12)) | BIT_A(PA(10))
			| BIT_A(PA(11)) | BIT_A(PA(4));
const uint32_t scan_mask_b = BIT_B(PB(18)) | BIT_B(PB(0)) | BIT_B(PB(7))
			| BIT_B(PB(9)) | BIT_B(PB(8)) | BIT_B(PB(15)) | BIT_B(PB(14))
			| BIT_B(PB(13)) | BIT_B(PB(12)) | BIT_B(PB(5)) | BIT_B(PB(3))
			| BIT_B(PB(4)) | BIT_B(PB(2)) | BIT_B(PB(1)) | BIT_B(PIN_T)
			| BIT_B(PB(21)) | BIT_B(PB(20)) | BIT_B(PB(19));

const uint32_t scan_high_a[SCAN_PAIRS] = {
	BIT_A(PA(15)), 0, 0, 0, BIT_A(PA(12)), BIT_A(PA(10)), BIT_A(PA(11)), 0,
	0, 0, 0, 0, 0, 0, BIT_A(PA(4)), 0,
	0, 0, 0, 0, 0, 0,
};
const uint32_t scan_high_b[SCAN_PAIRS] = {
	0, BIT_B(PB(18)), BIT_B(PB(0)), BIT_B(PB(7)), 0, 0, 0, BIT_B(PB(9)),
	BIT_B(PB(8)), BIT_B(PB(15)), BIT_B(PB(14)), BIT_B(PB(13)), BIT_B(PB(12)),
	BIT_B(PB(5)), 0, BIT_B(PB(3)),
	BIT_B(PB(4)), BIT_B(PB(2)), BIT_B(PB(1)), BIT_B(PIN_T), BIT_B(PB(21)),
	BIT_B(PB(20)),
};

void scan_build_pair(int p, const uint8_t *levels, scan_state_t *states,
			const scan_cfg_t *cfg)
{
	uint32_t mask_a[SCAN_LEVELS] = { 0 }, mask_b[SCAN_LEVELS] = { 0 };
	uint8_t count[SCAN_LEVELS] = { 0 };
	uint32_t on_a = 0, on_b = 0;
	int lit = 0;

	for (int j = 0; j < SCAN_LEDS; j++) {
		// the two swapped LEDs
		int level = levels[p == 0 && j < 2 ? j ^ 1 : j] & (SCAN_LEVELS - 1);
		if (!level)
			continue;
		uint8_t pin = pins[j < p ? j : j + 1];
		mask_a[level] |= BIT_A(pin);
		mask_b[level] |= BIT_B(pin);
		count[level]++;
		on_a |= BIT_A(pin);
		on_b |= BIT_B(pin);
		lit++;
	}

	uint32_t light = 0;
	for (int level = 1; level < SCAN_LEVELS; level++) {
		if (!count[level])
			continue;

		// Until the LEDs of this level have their light
		uint32_t dt = (cfg->light[level] - light) * cfg->slot / 1024;
		if (cfg->share != 0xFFFF)
			dt = dt * (lit * 16 + cfg->share)
						/ (SCAN_LEDS * 16 + cfg->share);
		if (dt < cfg->min_dt)
			dt = cfg->min_dt;
		light = cfg->light[level];

		// More than 5 LEDs: as in the FOSSASIA firmware
		int strong = cfg->drive == DRIVE_BY_COUNT ? lit > 5
					: cfg->drive == DRIVE_STRONG;
		states->dir_a = on_a | scan_high_a[p] | (strong ? SCAN_STRONG : 0);
		states->dir_b = on_b | scan_high_b[p];
		states->dt = dt;
		states++;

		on_a &= ~mask_a[level];
		on_b &= ~mask_b[level];
		lit -= count[level];
	}
	states->dir_a = 0;
	states->dir_b = 0;
	states->dt = 0;
}
