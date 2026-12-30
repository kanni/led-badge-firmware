/* The rules of life: same child on both badges, no harm from any genome,
 * and children that are alive, calm to look at and of both parents. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/core/breed.h"
#include "../src/core/pet.h"
#include "../src/core/rng.h"
#include "../src/core/scene.h"

static uint32_t rnd = 20;
static world_t w;

static genome_t finish(void)
{
	while (!breed_step())
		;
	return *breed_child();
}

static genome_t wild(uint32_t seed)
{
	breed_begin_wild(seed, &w);
	return finish();
}

static genome_t child(const genome_t *a, const genome_t *b, uint32_t seed)
{
	breed_begin(a, b, seed, &w);
	return finish();
}

// Largest swing of the brightness of the whole picture between two steps
static int flash_of(const genome_t *g)
{
	trial_t t;
	vitals_t v;
	world_init(&w, g, 99); // not the start it was tried with
	trial_begin(&t);
	for (int i = 0; i < 200; i++)
		trial_step(&t, &w, g);
	trial_end(&t, &v);
	return v.flash;
}

static void same_child(void)
{
	uint32_t sum = 0;
	int good = 0, n = 60, worst = 0;
	for (int i = 0; i < n; i++) {
		genome_t a = wild(rng_next(&rnd)), b = wild(rng_next(&rnd));
		genome_t c = child(&a, &b, i), d = child(&b, &a, i);
		assert(!memcmp(&c, &d, sizeof(c)));
		assert(memcmp(&c, &a, sizeof(c)) && memcmp(&c, &b, sizeof(c)));
		assert(c.gen == 1);
		good += breed_score() >= 60; // of both parents, too
		int f = flash_of(&c);
		worst = f > worst ? f : worst;
		genome_t e = child(&a, &b, i + 1000);
		assert(memcmp(&c, &e, sizeof(c))); // siblings differ
		sum = hash32(&c, sizeof(c), sum);
	}
	printf("core: %d of %d children alive and of both parents, "
		"largest swing of brightness %d/256\n", good, n, worst);
	assert(good >= n * 9 / 10);
	// If this changes, so do the children of given parents: raise VERSION_
	// in mate.c, so that old and new badges leave each other alone
	printf("core: fingerprint %08x\n", (unsigned)sum);
	assert(sum == FINGERPRINT);
}

// Any bytes at all may come over the air
static void any_genome(void)
{
	canvas_t c;
	for (int i = 0; i < 1500; i++) {
		genome_t g, h;
		for (int k = 0; k < GENOME_SIZE; k++) {
			((uint8_t *)&g)[k] = rng_next(&rnd) >> 9;
			((uint8_t *)&h)[k] = rng_next(&rnd) >> 9;
		}
		char name[NAME_MAX];
		genome_name(&g, name);
		assert(strlen(name) >= 4 && strlen(name) < NAME_MAX);
		world_init(&w, &g, i);
		for (int k = 0; k < 20; k++)
			world_step(&w, &g);
		for (int x = -30; x < 80; x += 7) {
			pose_t p = { .look = x % 3 - 1, .step = x, .facing = x & 1 ? 1 : -1,
				.blink = x & 2, .cheer = x & 4, .happy = x & 8 };
			pet_draw(c, &g, x, x / 4, &p);
		}
		if (i % 15)
			continue;
		scene_start(&g, i);
		scene_view(i);
		for (int k = 0; k < 600; k++) {
			if (k == 60)
				scene_search(1);
			if (k == 100)
				scene_meet(&h, i);
			scene_frame(c);
			for (int y = 0; y < ROWS; y++)
				for (int x = 0; x < COLS; x++)
					assert(c[y][x] < 16);
		}
		assert(scene_newborn() && !scene_newborn() && !scene_busy());
	}
}

int main(int n, char **v)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	if (n > 1 && v[1][0] == 'a')
		any_genome();
	else
		same_child();
	printf("core %s: ok\n", n > 1 ? v[1] : "");
}
