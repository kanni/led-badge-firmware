#ifndef __SAVED_H__
#define __SAVED_H__

#include "core/genome.h"

/*
 * What outlasts a restart, in data flash:
 *   0x0000 - 0x1FFF  32 pages of 256 bytes, one creature each. A new one
 *                    goes to the page after the last one. So the flash wears
 *                    evenly, a power cut during a birth costs nothing, and
 *                    the last 31 ancestors are still there.
 *   0x7E00           brightness
 */
#define SAVED_SLOTS 32

// met: how many children the badge has had
int saved_load(genome_t *g, uint16_t *met);          // the newest one. 0: there is none.
void saved_add(const genome_t *g, uint16_t met);

typedef struct {
	uint32_t number;                // 1 is the first one since the reset
	uint16_t met;                   // children the badge had had by then
} saved_info_t;
// back = 0: the newest, 1: the one before
int saved_before(int back, genome_t *g, saved_info_t *info);
uint32_t saved_count(void);             // number of the newest, 0: none
void saved_reset(void);                 // forgets all of them and the brightness

int saved_brightness(void);
void saved_set_brightness(uint8_t level);

#endif
