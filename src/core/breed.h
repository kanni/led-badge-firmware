#ifndef __BREED_H__
#define __BREED_H__

#include "genome.h"
#include "world.h"

/*
 * Mating. Both badges call this with the same two parents, in either order,
 * and the same seed, and get the same child. It is not one step but a
 * search: children are drawn up one after the other and their worlds tried
 * out, until there is one that neither dies nor freezes nor flashes, and
 * whose world needs what each of its parents gave it. breed_step() does a
 * small part of that and returns 1 when the child is there.
 *
 * The caller lends a world for the trials, as RAM is short.
 */
void breed_begin(const genome_t *a, const genome_t *b, uint32_t seed,
			world_t *w);
// The same search for a wild creature
void breed_begin_wild(uint32_t seed, world_t *w);
int breed_step(void);
const genome_t *breed_child(void);

// For the tests
int breed_tried(void);
int breed_score(void);

#endif
