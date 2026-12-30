/*
 * A hall of 200 badges that meet at random, for 200 generations: what
 * becomes of the creatures? Prints numbers to stderr, and the genomes of six
 * badges per generation, as they come, as the HALL line of page.html.
 *
 *   gcc -O2 -Isrc/core preview/generations.c src/core/[bgw]*.c -o /tmp/hall
 *   /tmp/hall 1
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "breed.h"
#include "rng.h"

#define N     200
#define SHOWN 6

static genome_t pop[N];
static world_t w;

static genome_t finish(void)
{
	while (!breed_step())
		;
	return *breed_child();
}

static int by_value(const void *a, const void *b)
{
	return *(const int *)a - *(const int *)b;
}

static int middle_gen(void)
{
	int g[N];
	for (int i = 0; i < N; i++)
		g[i] = pop[i].gen;
	qsort(g, N, sizeof(int), by_value);
	return g[N / 2];
}

static int is_new(int i) // the two of a pair are the same
{
	for (int j = 0; j < i; j++)
		if (!memcmp(&pop[i], &pop[j], sizeof(genome_t)))
			return 0;
	return 1;
}

static void report(int gen, double meetings)
{
	int with[OP_COUNT] = { 0 }, distinct = 0, shown = 0;
	for (int i = 0; i < N; i++) {
		int has = 0, n = is_new(i);
		distinct += n;
		for (int k = 0; k < CODE_LEN; k++)
			has |= 1 << INS_OP(&pop[i].code[k]);
		for (int k = 0; k < OP_COUNT; k++)
			with[k] += has >> k & 1;
		if (n && shown++ < SHOWN) {
			for (int k = 0; k < GENOME_SIZE; k++)
				printf("%02x", ((uint8_t *)&pop[i])[k]);
		}
	}
	fprintf(stderr, "gen %3d, %4.1f meetings a badge, %d different;"
		" %% of worlds with operation 1..15:", gen, meetings, distinct);
	for (int k = 1; k < OP_COUNT; k++)
		fprintf(stderr, " %d", with[k] * 100 / N);
	fprintf(stderr, "\n");
}

int main(int argc, char **argv)
{
	static const int stops[] = { 0, 10, 20, 100, 200 };
	uint32_t r = (argc > 1 ? atoi(argv[1]) : 1) * 7919;
	int met = 0;

	for (int i = 0; i < N; i++) {
		breed_begin_wild(rng_next(&r), &w);
		pop[i] = finish();
	}
	for (int s = 0; s < 5; ) {
		if (middle_gen() >= stops[s]) {
			report(stops[s++], met * 2. / N);
			continue;
		}
		for (int m = 0; m < N / 20; m++, met++) {
			int a = rng_below(&r, N), b;
			do
				b = rng_below(&r, N);
			while (a == b);
			breed_begin(&pop[a], &pop[b], rng_next(&r), &w);
			genome_t c = finish();
			pop[a] = pop[b] = c;
		}
	}
	printf("\n");
}
