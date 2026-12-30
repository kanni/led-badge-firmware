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
int saved_before(int back, genome_t *g); // back = 1: the one before the newest

int saved_brightness(void);
void saved_set_brightness(uint8_t level);

#endif
