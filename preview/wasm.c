/*
 * One badge for the browser: src/core compiled to WebAssembly, with the keys
 * and the air as functions. Each badge on the page is an instance of its own.
 */
#include <string.h>
#include "../src/core/breed.h"
#include "../src/core/mate.h"
#include "../src/core/pet.h"
#include "../src/core/rng.h"
#include "../src/core/scene.h"

#define EXPORT(name) __attribute__((export_name(#name))) name

// There is no C library here
void *memcpy(void *d, const void *s, size_t n)
{
	for (size_t i = 0; i < n; i++)
		((char *)d)[i] = ((const char *)s)[i];
	return d;
}

void *memset(void *d, int c, size_t n)
{
	for (size_t i = 0; i < n; i++)
		((char *)d)[i] = c;
	return d;
}

void *memmove(void *d, const void *s, size_t n)
{
	if ((char *)d < (const char *)s)
		return memcpy(d, s, n);
	while (n--)
		((char *)d)[n] = ((const char *)s)[n];
	return d;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const unsigned char *p = a, *q = b;
	for (; n; n--, p++, q++)
		if (*p != *q)
			return *p - *q;
	return 0;
}

unsigned long strlen(const char *s)
{
	unsigned long n = 0;
	while (s[n])
		n++;
	return n;
}

static canvas_t canvas;
static uint8_t io[64]; // what goes in and out
static int searching;
static uint32_t linger;

uint8_t *EXPORT(get_canvas)(void) { return &canvas[0][0]; }
uint8_t *EXPORT(get_io)(void) { return io; }
uint32_t EXPORT(hash_io)(int len) { return hash32(io, len, 0); }

// Starts with the wild creature of that number, without an egg
void EXPORT(start)(uint32_t seed)
{
	static world_t w;
	breed_begin_wild(seed, &w);
	while (!breed_step())
		;
	scene_set_met(0);
	scene_start(breed_child(), seed);
}

// Starts with the genome in io
void EXPORT(start_io)(uint32_t rnd)
{
	scene_set_met(0);
	scene_start((genome_t *)io, rnd);
}

void EXPORT(frame)(void) { scene_frame(canvas); }
void EXPORT(view)(int v) { scene_view(v); }
void EXPORT(next_view)(void) { scene_next_view(); }
int EXPORT(view_now)(void) { return scene_view_now(); }
void EXPORT(wild)(uint32_t seed) { scene_wild(seed); }
int EXPORT(busy)(void) { return scene_busy(); }
int EXPORT(looking)(void) { return searching; }
void EXPORT(set_met)(int n) { scene_set_met(n); }
// The oddity that came last, -1 if there is none
int EXPORT(last_odd)(void)
{
	int n = pet_oddities(scene_genome());
	return n ? pet_oddity(scene_genome(), n - 1) : -1;
}
int EXPORT(gen)(void) { return scene_genome()->gen; }
void EXPORT(get_name)(void) { genome_name(scene_genome(), (char *)io); }
void EXPORT(get_genome)(void) { memcpy(io, scene_genome(), GENOME_SIZE); }

void EXPORT(search)(int on, uint32_t session)
{
	searching = on;
	linger = 0;
	if (on)
		mate_begin(scene_genome(), session);
	scene_search(on);
}

// The next advertisement in io, 0 if the radio is silent
int EXPORT(send)(uint32_t now)
{
	return searching || now < linger ? mate_ad(io) : 0;
}

// Hears the advertisement in io
void EXPORT(hear)(int rssi, uint32_t now)
{
	genome_t partner;
	uint32_t seed;
	if (!searching)
		return;
	mate_hear(io, MATE_AD_LEN, rssi, now);
	if (mate_decided(now, &partner, &seed)) {
		searching = 0;
		linger = now + MATE_LINGER_MS;
		scene_meet(&partner, seed);
	}
}
