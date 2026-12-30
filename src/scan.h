#ifndef __SCAN_H__
#define __SCAN_H__

#include <stdint.h>

#define SCAN_PAIRS  22 // one LED pin feeds a pair of columns
#define SCAN_LEDS   22 // LEDs of a pair
// The levels that can be lit in one pair, and the end. The two pictures of
// states are the largest thing in RAM, so display.c brings the 15 levels down
// to 10. The test tries all 15.
#ifndef SCAN_STATES
#define SCAN_STATES 11
#endif
#define SCAN_LEVELS 16

/*
 * What a pair of columns does in its slot: a list of states. In each one
 * the ports are written and then left alone for dt timer counts. All LEDs of
 * the pair that are lit at all go on in the first state. From state to state
 * the ones of the lowest level that is still on go off. dt == 0 ends the
 * list: everything is off for the rest of the slot.
 */
typedef struct {
	uint32_t dir_b; // LED pins of port B that are outputs
	uint16_t dir_a; // the same for port A. Bit 0: they drive 20 mA, not 5.
	uint16_t dt;
} scan_state_t;

#define SCAN_STRONG 1 // in dir_a. PA0 is not an LED pin.

// LED pins of each port, and the pin of each pair that is driven high
extern const uint32_t scan_mask_a, scan_mask_b;
extern const uint32_t scan_high_a[SCAN_PAIRS], scan_high_b[SCAN_PAIRS];

// When the driven pins of a pair switch from 5 mA to 20 mA
enum { DRIVE_BY_COUNT, DRIVE_STRONG, DRIVE_WEAK };

typedef struct {
	uint32_t slot;      // timer counts an LED of the highest level is lit
	                    // when all 22 of its pair are
	uint16_t min_dt;    // shortest state the display can do
	uint16_t light[SCAN_LEVELS]; // light of each level, 1024 is all of it
	uint16_t share;     // how much the LEDs of a pair take light from each
	                    // other, see scan.c. 0xFFFF: not accounted for.
	uint8_t drive;
} scan_cfg_t;

// levels: 22 per pair, LED 0 is row 0 of the left column, LED 1 row 0 of
// the right column, LED 2 row 1 of the left column and so on
void scan_build_pair(int pair, const uint8_t *levels, scan_state_t *states,
			const scan_cfg_t *cfg);

#endif
