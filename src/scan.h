#ifndef __SCAN_H__
#define __SCAN_H__

#include <stdint.h>

#define SCAN_PAIRS 22 // one LED pin feeds a pair of columns

// What to put on the two ports to light one pair of columns
typedef struct {
	uint32_t dir_a, dir_b; // LED pins that are outputs
	uint32_t strong;       // all bits set with more than 5 LEDs: they
	                       // then drive 20 mA instead of 5
} scan_slot_t;

// LED pins of each port, and the pin of each pair that is driven high
extern const uint32_t scan_mask_a, scan_mask_b;
extern const uint32_t scan_high_a[SCAN_PAIRS], scan_high_b[SCAN_PAIRS];

// When all driven pins of a pair switch from 5 mA to 20 mA
enum { DRIVE_BY_COUNT, DRIVE_STRONG, DRIVE_WEAK };
extern uint8_t scan_drive;

// cols: 44 columns, bit 0 is the top row
void scan_build(const uint16_t *cols, scan_slot_t *slots);

#endif
