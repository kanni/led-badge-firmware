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
 * Taken from the FOSSASIA Badge Magic firmware (leddrv.c), Apache-2.0. The
 * test in test/test_scan.c compares the two.
 */
#include "scan.h"

#define PA(n) (n)
#define PB(n) (32 + (n))
#define LED_PINS 23

static const uint8_t pins[LED_PINS] = {
	PA(15), PB(18), PB(0),  PB(7),  PA(12), PA(10), PA(11), PB(9),  // A - H
	PB(8),  PB(15), PB(14), PB(13), PB(12), PB(5),  PA(4),  PB(3),  // I - P
	PB(4),  PB(2),  PB(1),  PB(6),  PB(21), PB(20), PB(19),         // Q - W
};

#define BIT_A(p) ((p) < 32 ? 1u << (p) : 0)
#define BIT_B(p) ((p) < 32 ? 0 : 1u << ((p) - 32))

const uint32_t scan_mask_a = BIT_A(PA(15)) | BIT_A(PA(12)) | BIT_A(PA(10))
			| BIT_A(PA(11)) | BIT_A(PA(4));
const uint32_t scan_mask_b = BIT_B(PB(18)) | BIT_B(PB(0)) | BIT_B(PB(7))
			| BIT_B(PB(9)) | BIT_B(PB(8)) | BIT_B(PB(15)) | BIT_B(PB(14))
			| BIT_B(PB(13)) | BIT_B(PB(12)) | BIT_B(PB(5)) | BIT_B(PB(3))
			| BIT_B(PB(4)) | BIT_B(PB(2)) | BIT_B(PB(1)) | BIT_B(PB(6))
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
	BIT_B(PB(4)), BIT_B(PB(2)), BIT_B(PB(1)), BIT_B(PB(6)), BIT_B(PB(21)),
	BIT_B(PB(20)),
};

uint8_t scan_drive = DRIVE_BY_COUNT;

void scan_build(const uint16_t *cols, scan_slot_t *slots)
{
	for (int p = 0; p < SCAN_PAIRS; p++) {
		uint16_t c0 = cols[2 * p], c1 = cols[2 * p + 1];
		uint32_t a = scan_high_a[p], b = scan_high_b[p];
		int lit = 0;

		if (p == 0) { // the two swapped LEDs
			uint16_t t = (c0 ^ c1) & 1;
			c0 ^= t;
			c1 ^= t;
		}

		for (int j = 0; j < 22; j++) {
			if (!((j & 1 ? c1 : c0) >> (j >> 1) & 1))
				continue;
			uint8_t pin = pins[j < p ? j : j + 1];
			a |= BIT_A(pin);
			b |= BIT_B(pin);
			lit++;
		}

		slots[p].dir_a = a;
		slots[p].dir_b = b;
		// More than 5 LEDs: as in the FOSSASIA firmware
		int strong = scan_drive == DRIVE_BY_COUNT ? lit > 5
					: scan_drive == DRIVE_STRONG;
		slots[p].strong = strong ? 0xFFFFFFFF : 0;
	}
}
