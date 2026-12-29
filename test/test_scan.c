/*
 * Compares scan_build() with the LED driver of the FOSSASIA firmware
 * (test/ref/leddrv.c, built with LED_T_PB6, as for this board): for every
 * pair of columns both must put the same on the LED pins.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ref/leddrv.h"
#include "../src/scan.h"

uint8_t fake_pa[0x20], fake_pb[0x20];

static uint32_t reg(uint8_t *port, int offs)
{
	uint32_t v;
	memcpy(&v, port + offs, 4);
	return v;
}

static void check(const uint16_t *cols, const char *what)
{
	scan_slot_t slots[SCAN_PAIRS];
	scan_build(cols, slots);

	for (int p = 0; p < SCAN_PAIRS; p++) {
		// Other pins must be left alone by the driver; the test fills
		// them with a pattern and looks only at the LED pins
		led_write2dcol(p, cols[2 * p], cols[2 * p + 1]);
		uint32_t want[6] = {
			reg(fake_pa, GPIO_DIR) & scan_mask_a,
			reg(fake_pb, GPIO_DIR) & scan_mask_b,
			reg(fake_pa, GPIO_OUT) & reg(fake_pa, GPIO_DIR) & scan_mask_a,
			reg(fake_pb, GPIO_OUT) & reg(fake_pb, GPIO_DIR) & scan_mask_b,
			reg(fake_pa, GPIO_PD_DRV) & scan_mask_a,
			reg(fake_pb, GPIO_PD_DRV) & scan_mask_b,
		};
		uint32_t got[6] = {
			slots[p].dir_a, slots[p].dir_b,
			scan_high_a[p], scan_high_b[p],
			slots[p].strong ? slots[p].dir_a : 0,
			slots[p].strong ? slots[p].dir_b : 0,
		};
		if (memcmp(want, got, sizeof(want))) {
			printf("FAIL %s, pair %d\n", what, p);
			for (int i = 0; i < 6; i++)
				printf("  %08x want %08x\n", got[i], want[i]);
			exit(1);
		}
	}
}

int main(void)
{
	uint16_t cols[44];
	led_init();

	memset(cols, 0, sizeof(cols));
	check(cols, "dark");
	for (int i = 0; i < 44; i++) cols[i] = 0x7FF;
	check(cols, "all on");

	// Every LED on its own
	for (int c = 0; c < 44; c++)
		for (int r = 0; r < 11; r++) {
			memset(cols, 0, sizeof(cols));
			cols[c] = 1 << r;
			check(cols, "single LED");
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
		check(cols, "random");
	}

	// The masks are the pins themselves
	uint32_t a = 0, b = 0;
	for (int p = 0; p < SCAN_PAIRS; p++) {
		a |= scan_high_a[p];
		b |= scan_high_b[p];
	}
	if ((a | 0) != scan_mask_a || (b | (1u << 19)) != scan_mask_b) {
		printf("FAIL masks\n");
		return 1;
	}

	printf("ok\n");
	return 0;
}
