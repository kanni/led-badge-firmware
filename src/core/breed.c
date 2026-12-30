/*
 * The search for a creature that is alive: candidates are drawn up one after
 * the other, and the world of each is run for a while.
 */
#include <string.h>
#include "breed.h"
#include "rng.h"

#define GOOD       60
#define CANDIDATES 24

// Has the child something of both? Its world is run again without what one
// parent gave, then without what the other gave. After CHECK_STEPS both must
// look different from the whole in at least CHECK_CELLS cells.
#define CHECK_STEPS 40
#define CHECK_CELLS 30
enum { WHOLE, WITHOUT_A, WITHOUT_B };

static struct {
	genome_t a, b, now, best;
	uint32_t rng, seed;
	int8_t best_score;
	uint8_t wild, tried, done;
	uint8_t phase, n;
	int8_t score;
	uint8_t origin[CODE_LEN];
	uint8_t whole[ROWS][COLS / 2]; // the child's world at CHECK_STEPS
	genome_t part;
	world_t *w;             // lent by the caller
	trial_t t;
} br;

static int seen(int y, int x) // 2 LEDs of the world, 4 bits each
{
	return (br.w->p[0][y][2 * x] & 0xF0) | br.w->p[0][y][2 * x + 1] >> 4;
}

static void candidate(void)
{
	if (br.wild)
		genome_wild(&br.now, br.seed + br.tried * 7919u);
	else
		genome_cross(&br.now, &br.a, &br.b, &br.rng, br.origin);
	world_init(br.w, &br.now, 0);
	trial_begin(&br.t);
	br.phase = WHOLE;
}

static void leave_out(int parent)
{
	br.phase = parent ? WITHOUT_B : WITHOUT_A;
	br.part = br.now;
	for (int i = 0; i < CODE_LEN; i++)
		if (br.origin[i] == parent)
			memset(&br.part.code[i], 0, sizeof(ins_t));
	world_init(br.w, &br.part, 0);
	br.n = 0;
}

static int differs(void)
{
	int n = 0;
	for (int y = 0; y < ROWS; y++) {
		for (int x = 0; x < COLS / 2; x++) {
			int p = seen(y, x), q = br.whole[y][x];
			int hi = (p >> 4) - (q >> 4), lo = (p & 15) - (q & 15);
			n += (hi > 2 || hi < -2) + (lo > 2 || lo < -2);
		}
	}
	return n >= CHECK_CELLS;
}

// The candidate has its score. 1 when the search is over.
static int judged(void)
{
	if (br.score > br.best_score) {
		br.best_score = br.score;
		br.best = br.now;
	}
	br.tried++;
	if (br.best_score >= GOOD || br.tried >= CANDIDATES)
		return br.done = 1;
	candidate();
	return 0;
}

static void begin(uint32_t seed)
{
	br.seed = seed;
	br.rng = seed;
	br.best_score = -1;
	br.tried = 0;
	br.done = 0;
	candidate();
}

void breed_begin(const genome_t *a, const genome_t *b, uint32_t seed,
			world_t *w)
{
	br.w = w;
	// The order must not matter
	int swap = memcmp(a, b, sizeof(*a)) > 0;
	br.a = swap ? *b : *a;
	br.b = swap ? *a : *b;
	br.wild = 0;
	begin(hash32(&br.a, 2 * sizeof(genome_t), seed));
}

void breed_begin_wild(uint32_t seed, world_t *w)
{
	br.w = w;
	br.wild = 1;
	begin(seed);
}

int breed_step(void)
{
	if (br.done)
		return 1;

	if (br.phase != WHOLE) {
		world_step(br.w, &br.part);
		if (++br.n < CHECK_STEPS)
			return 0;
		if (!differs()) {
			br.score /= 2; // only if nothing better comes
			return judged();
		}
		if (br.phase == WITHOUT_B)
			return judged();
		leave_out(1);
		return 0;
	}

	trial_step(&br.t, br.w, &br.now);
	if (br.t.n == CHECK_STEPS)
		for (int y = 0; y < ROWS; y++)
			for (int x = 0; x < COLS / 2; x++)
				br.whole[y][x] = seen(y, x);

	// Dead or dark after the first steps: no need to look any longer
	int hopeless = br.t.n == TRIAL_SKIP + 24
				&& (br.t.frozen > 20 || br.t.change < 24 * 4);
	if (br.t.n < TRIAL_STEPS && !hopeless)
		return 0;

	vitals_t v;
	trial_end(&br.t, &v);
	br.score = hopeless ? 0 : vitals_score(&v);
	if (br.wild || br.score < GOOD)
		return judged();
	leave_out(0);
	return 0;
}

const genome_t *breed_child(void)
{
	return &br.best;
}

int breed_tried(void) { return br.tried; }
int breed_score(void) { return br.best_score; }
