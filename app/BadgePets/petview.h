#ifndef PETVIEW_H
#define PETVIEW_H

#include <stdint.h>
#include "../../src/core/genome.h"
#include "../../src/core/pet.h"

/*
 * A creature in its world, drawn by the code of the badge. All of them share
 * the memory the world works in: only for the main thread.
 */
typedef struct petview petview_t;

petview_t *petview_new(const uint8_t *genome, uint32_t seed);
void petview_free(petview_t *v);
// The next frame, 20 a second. 44 x 11 levels, 0 to 15.
void petview_frame(petview_t *v, uint8_t *levels);

// Name, and oddity number i or -1
void petview_name(const uint8_t *genome, char *out);
int petview_oddity(const uint8_t *genome, int i);

#endif
