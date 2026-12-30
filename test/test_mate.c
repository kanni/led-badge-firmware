/* Badges in a hall that hear each other badly: do pairs form, do both of a
 * pair know it, and is the partner the one that stands next to you? */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/core/rng.h"
#include "../src/core/genome.h"

// Each badge has the state of mate.c to itself
#define MAX_BADGES 12
#include "../src/core/mate.c"

typedef struct {
	genome_t own;
	uint32_t me;
	peer_t peers[PEERS];
	int chosen;
	uint32_t since;
	uint8_t ready, decided, turn;
} state_t;

static void swap_in(const state_t *s)
{
	own = s->own;
	me = s->me;
	memcpy(peers, s->peers, sizeof(peers));
	chosen = s->chosen < 0 ? NULL : &peers[s->chosen];
	since = s->since;
	ready = s->ready;
	decided = s->decided;
	turn = s->turn;
}

static void swap_out(state_t *s)
{
	s->own = own;
	s->me = me;
	memcpy(s->peers, peers, sizeof(peers));
	s->chosen = chosen ? chosen - peers : -1;
	s->since = since;
	s->ready = ready;
	s->decided = decided;
	s->turn = turn;
}

static uint32_t rnd = 7;

// Pairs 2i, 2i + 1 stand together. loss in percent. Returns the time in ms
// until all have decided, or -1.
static int run(int n, int loss, int *half, int *stranger)
{
	static state_t s[MAX_BADGES];
	int partner[MAX_BADGES], when[MAX_BADGES], start[MAX_BADGES];
	uint32_t seed[MAX_BADGES];
	int last = -1;

	for (int i = 0; i < n; i++) {
		genome_t g;
		genome_wild(&g, rng_next(&rnd));
		mate_begin(&g, rng_next(&rnd));
		swap_out(&s[i]);
		partner[i] = -1;
		start[i] = rng_below(&rnd, 3000);
	}
	for (int t = 0; t < 60000; t += 20) {
		for (int i = 0; i < n; i++) {
			// sent every 100 ms, at a time of its own
			if (t < start[i] || (t - start[i]) / 20 % 5
				|| (partner[i] >= 0 && t > when[i] + MATE_LINGER_MS))
				continue;
			uint8_t ad[MATE_AD_LEN];
			swap_in(&s[i]);
			mate_ad(ad);
			swap_out(&s[i]);
			for (int k = 0; k < n; k++) {
				if (k == i || t < start[k] || (int)rng_below(&rnd, 100) < loss)
					continue;
				int rssi = (i ^ k) == 1 ? -50 : -64;
				rssi += (int)rng_below(&rnd, 13) - 6;
				genome_t g;
				swap_in(&s[k]);
				mate_hear(ad, MATE_AD_LEN, rssi, t);
				if (mate_decided(t, &g, &seed[k])) {
					partner[k] = -2;
					for (int j = 0; j < n; j++)
						if (!memcmp(&g, &s[j].own, sizeof(g)))
							partner[k] = j;
					assert(partner[k] >= 0); // no mixed up genomes
					when[k] = t;
					last = t;
				}
				swap_out(&s[k]);
			}
		}
	}
	int all = 1;
	for (int i = 0; i < n; i++) {
		if (partner[i] < 0) {
			all = 0;
		} else if (partner[partner[i]] != i) {
			++*half;
		} else {
			assert(seed[i] == seed[partner[i]]);
			*stranger += partner[i] != (i ^ 1);
		}
	}
	return all ? last : -1;
}

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	static const struct { int n, loss; } cases[] = {
		{ 2, 0 }, { 2, 70 }, { 2, 90 }, { 6, 50 }, { 12, 70 },
	};
	for (int c = 0; c < 5; c++) {
		int half = 0, stranger = 0, none = 0, longest = 0, runs = 150;
		long sum = 0;
		for (int i = 0; i < runs; i++) {
			int t = run(cases[c].n, cases[c].loss, &half, &stranger);
			none += t < 0;
			sum += t < 0 ? 0 : t;
			longest = t > longest ? t : longest;
		}
		printf("mate: %2d badges, %d %% lost: all paired in %.1f s, at most %.1f; "
			"not all %d, one-sided %d, with a stranger %d of %d\n",
			cases[c].n, cases[c].loss, runs > none ? sum / 1000. / (runs - none) : 0,
			longest / 1000., none, half, stranger, runs * cases[c].n);
		assert(half * 200 <= runs * cases[c].n); // at most 1 in 200
		assert(stranger * 10 <= runs * cases[c].n);  // at most 1 in 10
		if (cases[c].loss <= 70)
			assert(none * 20 <= runs);
	}
	// Rubbish from the air
	for (int i = 0; i < 200000; i++) {
		uint8_t ad[MATE_AD_LEN];
		genome_t g;
		uint32_t s;
		mate_ad(ad);
		for (int k = i & 1 ? 6 : 0; k < MATE_AD_LEN; k++)
			ad[k] = rng_next(&rnd) >> 11;
		mate_hear(ad, i % 40 ? MATE_AD_LEN : i % 32, -40, i);
		mate_decided(i, &g, &s);
	}
	puts("mate: ok");
}
