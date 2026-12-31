#include <stdlib.h>
#include <string.h>
#include "petview.h"
#include "../../src/core/rng.h"
#include "../../src/core/world.h"

struct petview {
	genome_t g;
	world_t world;
	pet_t pet;
	uint32_t rnd;
	unsigned t;
};

petview_t *petview_new(const uint8_t *genome, uint32_t seed)
{
	petview_t *v = calloc(1, sizeof(*v));
	memcpy(&v->g, genome, sizeof(v->g));
	v->rnd = seed;
	world_init(&v->world, &v->g, rng_next(&v->rnd));
	pet_init(&v->pet, rng_next(&v->rnd));
	return v;
}

void petview_free(petview_t *v)
{
	free(v);
}

// As VIEW_HOME in src/core/scene.c
void petview_frame(petview_t *v, uint8_t *levels)
{
	canvas_t c;

	if (v->t++ % (2 + v->g.tempo % 3) == 0) {
		uint32_t before = hash32(v->world.p[0], sizeof(v->world.p[0]), 0);
		world_step(&v->world, &v->g);
		if (hash32(v->world.p[0], sizeof(v->world.p[0]), 0) == before)
			v->world.still++;
		else if (v->world.still)
			v->world.still--;
		if (v->world.still > 12)
			world_soup(&v->world);
	}
	pet_step(&v->pet, &v->g);
	v->pet.pose.home = 1;
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++)
			c[y][x] = (v->world.p[0][y][x] >> 4) / 4;
	pet_show(c, &v->pet, &v->g);
	memcpy(levels, c, sizeof(c));
}

void petview_name(const uint8_t *genome, char *out)
{
	genome_t g;
	memcpy(&g, genome, sizeof(g));
	genome_name(&g, out);
}

int petview_oddity(const uint8_t *genome, int i)
{
	genome_t g;
	memcpy(&g, genome, sizeof(g));
	return i < pet_oddities(&g) ? pet_oddity(&g, i) : -1;
}
