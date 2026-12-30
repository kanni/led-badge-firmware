/*
 * Where creatures come from: wild ones out of a number, children out of two
 * parents.
 */
#include <string.h>
#include "genome.h"
#include "rng.h"
#include "world.h"

/* Names */

static const char syllables[32][3] = {
	"BO", "MI", "ZU", "KA", "LO", "PI", "TU", "NE", "RA", "WU", "FI",
	"GO", "SA", "JU", "DE", "VO", "YA", "KO", "LU", "MO", "NI", "PO",
	"QI", "RU", "TA", "XO", "ZI", "BU", "HA", "GI", "FU", "OX",
};

void genome_name(const genome_t *g, char *out)
{
	int n = (g->name[2] & 1) ? 3 : 2; // half of the names have a third one
	for (int i = 0; i < n; i++) {
		const char *s = syllables[i == 2 ? g->name[2] >> 3 : g->name[i] & 31];
		*out++ = s[0];
		*out++ = s[1];
	}
	*out = 0;
}

/* Wild creatures */

#define R(n) rng_below(rng, n)
// One statement per random number: C leaves open in which order the parts of
// an initializer are worked out, and compilers do differ.
#define ADD(op_, dst, src, a_, b_) do { \
		ins_t *ins = &g->code[n++]; \
		ins->op = OPCODE(op_, dst, src); \
		ins->a = (a_); \
		ins->b = (b_); \
	} while (0)

/*
 * Random programs are mostly dead or noise. Wild creatures therefore come
 * from ten families of programs that are known to be alive, with random
 * parameters. What happens to them in their children is up to chance.
 */
static void wild_code(genome_t *g, uint32_t *rng)
{
	// born with, stays with: bit n - 1 for n neighbours
	static const uint8_t life[][2] = {
		{ 0x04, 0x06 }, // B3/S23, Conway's Game of Life
		{ 0x24, 0x06 }, // B36/S23, HighLife
		{ 0xA4, 0x1A }, // B368/S245, Morley
		{ 0x24, 0x13 }, // B36/S125, 2x2
		{ 0x4C, 0x1C }, // B347/S345
		{ 0x44, 0x07 }, // B37/S123
		{ 0x84, 0x06 }, // B38/S23
	};
	static const uint8_t gens[][2] = {
		{ 0x02, 0x00 }, // B2/S, Brian's Brain
		{ 0x02, 0x1C }, // B2/S345, Star Wars
		{ 0x02, 0x0C }, // B2/S34
		{ 0x06, 0x02 }, // B23/S2
		{ 0x0A, 0x0E }, // B24/S234
	};
	static const uint8_t lines[] = { 30, 90, 110, 54, 22, 126, 150, 45, 73, 105, 182, 18 };
	int n = 0, i;

	memset(g->code, 0, sizeof(g->code));
	switch (R(10)) {
	case 0: // Life with trails
		i = R(7);
		ADD(OP_LIFE, 0, 0, life[i][0], life[i][1]);
		ADD(OP_DECAY, 0, 0, R(40), 0);
		ADD(OP_SPARK, 0, 0, 10 + R(30), 2);
		break;
	case 1: // excitable cells, waves of them
		i = R(5);
		ADD(OP_GENS, 0, 0, gens[i][0], gens[i][1]);
		ADD(OP_DECAY, 0, 0, 8 + R(50), 0);
		ADD(OP_SPARK, 0, 0, 20 + R(40), 1 + R(2));
		break;
	case 2: // spirals
		ADD(OP_CYCLE, 1, 1, R(11), R(2) ? 0 : 4 + R(2));
		ADD(OP_SPARK, 1, 1, R(20), 2);
		ADD(OP_CUT, 0, 1, R(256), R(60));
		break;
	case 3: // rain on water
		ADD(OP_WAVE, 1, 2, R(16), 0);
		ADD(OP_SPARK, 1, 1, 20 + R(44), R(3));
		ADD(OP_MIX, 0, 1, 6, 1 + R(3));
		break;
	case 4: // blobs that grow and shrink
		ADD(OP_REACT, 1, 1, R(256), R(256));
		ADD(OP_SHIFT, 1, 1, R(256), R(256));
		ADD(OP_SPARK, 1, 1, 30 + R(30), 2);
		ADD(OP_MIX, 0, 1, 0, 0);
		break;
	case 5: // a woven band that passes by
		ADD(OP_LINE, 1, 1, lines[R(12)], R(256));
		ADD(OP_MIX, 0, 1, 0, 0);
		if (R(2))
			ADD(OP_BLUR, 0, 0, 2 + R(5), 0);
		break;
	case 6: // contour lines of slow swell
		ADD(OP_SWELL, 1, 1, R(256), R(256));
		ADD(OP_CUT, 0, 1, R(256), R(100));
		break;
	case 7: // ants and their paths
		ADD(OP_ANTS, 0, 0, R(256), R(256));
		if (R(2))
			ADD(OP_DECAY, 0, 0, 0, 0);
		if (R(2))
			ADD(OP_MIRROR, 0, 0, R(3), 0);
		break;
	case 8: // Life seen through swell
		i = R(7);
		ADD(OP_LIFE, 1, 1, life[i][0], life[i][1]);
		ADD(OP_DECAY, 1, 1, R(24), 0);
		ADD(OP_SPARK, 1, 1, 20 + R(30), 2);
		ADD(OP_SWELL, 2, 2, R(256), R(256));
		ADD(OP_MIX, 0, 1, 0, 0);
		ADD(OP_MIX, 0, 2, 2 + 5 * R(2), 128);
		break;
	case 9: // kaleidoscope
		i = R(5);
		ADD(OP_GENS, 0, 0, gens[i][0], gens[i][1]);
		ADD(OP_DECAY, 0, 0, 4 + R(24), 0);
		ADD(OP_SPARK, 0, 0, 30 + R(30), 2);
		ADD(OP_MIRROR, 0, 0, R(3), 0);
		break;
	}
}

void genome_wild(genome_t *g, uint32_t seed)
{
	uint32_t state = hash32(&seed, sizeof(seed), 0x71D3), *rng = &state;

	memset(g, 0, sizeof(*g));
	g->format = GENOME_FORMAT;
	for (int i = 0; i < 3; i++)
		g->name[i] = R(256);
	g->tempo = R(256);
	g->seed[0] = R(256);
	g->seed[1] = R(256);
	for (int i = 0; i < B_COUNT; i++)
		g->body[i] = R(256);
	wild_code(g, rng);
}

/* Children. Which one it becomes is decided in breed.c. */

static int code_len(const genome_t *g)
{
	int n = 0;
	for (int i = 0; i < CODE_LEN; i++)
		n += INS_OP(&g->code[i]) != OP_NOP;
	return n;
}

// Instruction number i, NOPs not counted
static const ins_t *code_at(const genome_t *g, int i)
{
	for (int k = 0; k < CODE_LEN; k++)
		if (INS_OP(&g->code[k]) != OP_NOP && !i--)
			return &g->code[k];
	return &g->code[0];
}

/*
 * The child's program is made of instructions of both parents, always of
 * both: all of the shorter one or a stretch of it, and the same of the
 * other, one after the other or shuffled together like cards. Instructions
 * keep their planes, and all that is seen is in plane 0, so the two halves
 * work on each other's cells. origin says for each instruction which parent
 * it is from: 0, 1 or 2 for neither.
 */
static int full_of(const genome_t *g, int op) // may there be another one?
{
	int n = 0;
	for (int i = 0; i < CODE_LEN; i++)
		n += INS_OP(&g->code[i]) == op;
	return n >= (op == OP_ANTS || op == OP_SWELL || op == OP_CUT ? 1 : 2);
}

/*
 * Left to themselves, the few operations that pass the trials most easily
 * take over a whole hall within a hundred generations. So more than half of
 * the children get a program of a wild family on top, and no operation may
 * come up too often. See preview/generations.c.
 */
#define FRESH 5 // of 8 children

static void cross_code(genome_t *c, const genome_t *a, const genome_t *b,
			uint32_t *rng, uint8_t *origin)
{
	const genome_t *p[2] = { a, b };
	int len[2], from[2], at[2] = { 0, 0 }, n = 0;
	int fresh = R(8) < FRESH, share = fresh ? 3 : CODE_LEN / 2;

	memset(c->code, 0, sizeof(c->code));
	memset(origin, 2, CODE_LEN);
	for (int i = 0; i < 2; i++) {
		int have = code_len(p[i]);
		int most = have < share ? have : share;
		len[i] = have <= share && R(3) ? have
				: most ? 1 + (int)R(most) : 0;
		if (len[i] == 1 && have > 1)
			len[i] = 2;
		from[i] = have > len[i] ? R(have - len[i] + 1) : 0;
	}

	int shuffled = R(2), first = R(2);
	while (at[0] < len[0] || at[1] < len[1]) {
		int who = shuffled ? (int)R(2) : at[first] < len[first] ? first : !first;
		if (at[who] >= len[who])
			who = !who;
		const ins_t *x = code_at(p[who], from[who] + at[who]++);
		if (full_of(c, INS_OP(x)))
			continue;
		origin[n] = who;
		c->code[n++] = *x;
	}

	// Changes that come from neither parent
	for (int i = 0; i < n; i++) {
		ins_t *x = &c->code[i];
		if (!R(5))
			x->a ^= 1 << R(8);
		if (!R(5))
			x->b ^= 1 << R(8);
		if (!R(12)) // another plane
			x->op ^= 1 << R(4);
	}
	if (fresh) {
		genome_t w;
		wild_code(&w, rng);
		for (int k = 0; k < code_len(&w) && n < CODE_LEN; k++) {
			const ins_t *x = code_at(&w, k);
			if (!full_of(c, INS_OP(x)))
				c->code[n++] = *x;
		}
	}
}

void genome_cross(genome_t *c, const genome_t *a, const genome_t *b,
			uint32_t *rng, uint8_t origin[CODE_LEN])
{
	memset(c, 0, sizeof(*c));
	c->format = GENOME_FORMAT;
	int gen = (a->gen > b->gen ? a->gen : b->gen) + 1;
	c->gen = gen > 255 ? 255 : gen;

	// The name starts like one parent and goes on like the other
	int first = R(2);
	c->name[0] = (first ? a : b)->name[0];
	c->name[1] = (first ? b : a)->name[1];
	c->name[2] = R(4) ? (R(2) ? a : b)->name[2] : R(256);

	c->tempo = R(2) ? a->tempo : b->tempo;
	c->seed[0] = R(256);
	c->seed[1] = R(256);

	// The body: half of the genes from each, in random places
	uint32_t from_a = 0;
	for (int left = B_COUNT / 2; left; ) {
		uint32_t bit = 1u << R(B_COUNT);
		if (!(from_a & bit)) {
			from_a |= bit;
			left--;
		}
	}
	for (int i = 0; i < B_COUNT; i++)
		c->body[i] = (from_a >> i & 1 ? a : b)->body[i];
	c->body[R(B_COUNT)] = R(256);
	c->body[B_SKIN_SEED] = R(256);
	cross_code(c, a, b, rng, origin);
}
