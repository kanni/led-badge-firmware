/*
 * The world a creature lives in: a cellular automaton whose rule is a
 * program of up to 8 instructions, taken from the genome.
 *
 * There are 4 planes of 44 x 11 cells, a byte each, and the edges are joined
 * to the opposite edges. In every step of the world the instructions run one
 * after the other, each one over a whole plane. Plane 0 is what is seen; the
 * others are memory. A cell counts as alive from 192 up; what a dead cell
 * holds below that is its trail.
 *
 * Integers only. The host tests and the badge must get the same result.
 */
#include <string.h>
#include "world.h"
#include "rng.h"

#define ALIVE 192

typedef uint8_t plane_t[ROWS][COLS];

// A copy of a plane with its edges wrapped around it, 2 cells wide
#define PAD WORLD_PAD
#define in  world_scratch
uint8_t world_scratch[ROWS + 2 * PAD][COLS + 2 * PAD];

static const int8_t sine[64] = {
	0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126,
	127, 126, 125, 122, 117, 112, 106, 98, 90, 81, 71, 60, 49, 37, 25, 12,
	0, -12, -25, -37, -49, -60, -71, -81, -90, -98, -106, -112, -117, -122,
	-125, -126, -127, -126, -125, -122, -117, -112, -106, -98, -90, -81,
	-71, -60, -49, -37, -25, -12,
};

static void load(const plane_t src, int alive_only)
{
	for (int y = -PAD; y < ROWS + PAD; y++) {
		const uint8_t *s = src[(y + ROWS) % ROWS];
		uint8_t *d = in[y + PAD];
		if (alive_only) {
			for (int x = 0; x < COLS; x++)
				d[x + PAD] = s[x] >= ALIVE;
		} else {
			memcpy(d + PAD, s, COLS);
		}
		d[0] = d[COLS];
		d[1] = d[COLS + 1];
		d[COLS + PAD] = d[PAD];
		d[COLS + PAD + 1] = d[PAD + 1];
	}
}

// Sum of the 8 neighbours. c points into in[].
#define W (COLS + 2 * PAD)
static inline int sum4(const uint8_t *c)
{
	return c[-1] + c[1] + c[-W] + c[W];
}

static inline int sum8(const uint8_t *c)
{
	return sum4(c) + c[-W - 1] + c[-W + 1] + c[W - 1] + c[W + 1];
}

#define EACH_CELL \
	for (int y = 0; y < ROWS; y++) \
		for (int x = 0; x < COLS; x++)
#define IN(y, x) (&in[(y) + PAD][(x) + PAD])

static inline int clamp(int v)
{
	return v < 0 ? 0 : v > 255 ? 255 : v;
}

// a: born with 1 .. 8 neighbours, b: stays alive with 1 .. 8.
// refractory: a cell that still shows its trail cannot be born.
static void op_life(plane_t d, const plane_t s, int a, int b, int refractory)
{
	load(s, 1);
	EACH_CELL {
		int n = sum8(IN(y, x)), v = d[y][x];
		int bit = n ? 1 << (n - 1) : 0;
		if (v >= ALIVE)
			d[y][x] = (b & bit) ? 255 : ALIVE - 1;
		else if ((a & bit) && !(refractory && v >= 16))
			d[y][x] = 255;
	}
}

static void op_decay(plane_t d, int a)
{
	int by = 6 + (a & 63);
	EACH_CELL {
		int v = d[y][x];
		if (v < ALIVE)
			d[y][x] = v > by ? v - by : 0;
	}
}

// A cell in state n goes to n + 1 when enough neighbours are there already
static void op_cycle(plane_t d, int a, int b)
{
	int k = 4 + a % 11, need = 1 + (b & 3) % 3, all8 = b >> 2 & 1;
	load(d, 0);
	for (int y = 0; y < ROWS + 2 * PAD; y++)
		for (int x = 0; x < W; x++)
			in[y][x] = in[y][x] * k >> 8;
	EACH_CELL {
		const uint8_t *c = IN(y, x);
		int next = *c + 1 == k ? 0 : *c + 1;
		int n = (c[-1] == next) + (c[1] == next)
			+ (c[-W] == next) + (c[W] == next);
		if (all8)
			n += (c[-W - 1] == next) + (c[-W + 1] == next)
				+ (c[W - 1] == next) + (c[W + 1] == next);
		int v = n >= need ? next : *c;
		d[y][x] = (v * 256 + 128) / k;
	}
}

// d is the height of the water now, s what it was before. 128 is calm.
static void op_wave(plane_t d, plane_t s, int a)
{
	int damp = 2 + (a & 15);
	load(d, 0);
	EACH_CELL {
		const uint8_t *c = IN(y, x);
		int v = (sum4(c) - 512) / 2 - (s[y][x] - 128);
		v -= v * damp / 128;
		s[y][x] = *c;
		d[y][x] = clamp(v + 128);
	}
}

// Grows where the neighbourhood is about as bright as a says, shrinks
// everywhere else
static void op_react(plane_t d, const plane_t s, int a, int b)
{
	int centre = 40 + a % 120, width = 14 + (b & 31), rate = 12 + (b >> 5) * 6;
	load(s, 0);
	EACH_CELL {
		const uint8_t *c = IN(y, x);
		int m = (sum8(c) * 2 + c[-2] + c[2] + c[-2 * W] + c[2 * W]) / 20;
		int off = m > centre ? m - centre : centre - m;
		int v = d[y][x] + rate - rate * off / width;
		if (off > 2 * width)
			v = d[y][x] - rate;
		d[y][x] = clamp(v);
	}
}

static void op_shift(plane_t d, int a, int b, int t)
{
	int dx = a % 3 - 1, dy = (a >> 2) % 3 - 1;
	if (t % (1 + (b & 3)))
		return;
	if (!dx && !dy)
		dx = 1;
	load(d, 0);
	EACH_CELL {
		int way = (b & 4) && (y & 2) ? -1 : 1; // rows against each other
		d[y][x] = *IN(y - dy, x - dx * way);
	}
}

/*
 * A one-dimensional automaton with rule number a. Its line is one edge of
 * the plane, and the generations before it move away from it.
 */
static void op_line(plane_t d, int a, int b, uint32_t *rng)
{
	int flip = (b >> 2 & 3) == 0 ? (int)rng_below(rng, COLS * 4) : -1;
	if (b & 1) {
		// the line is a row, generations move up or down
		int edge = b & 2 ? 0 : ROWS - 1, next = b & 2 ? 1 : ROWS - 2;
		if (b & 2)
			memmove(d[1], d[0], (ROWS - 1) * COLS);
		else
			memmove(d[0], d[1], (ROWS - 1) * COLS);
		for (int x = 0; x < COLS; x++) {
			int i = (d[next][(x + COLS - 1) % COLS] >= ALIVE) << 2
				| (d[next][x] >= ALIVE) << 1
				| (d[next][(x + 1) % COLS] >= ALIVE);
			d[edge][x] = (a >> i & 1) ^ (x == flip) ? 255 : 0;
		}
	} else {
		int edge = b & 2 ? 0 : COLS - 1, next = b & 2 ? 1 : COLS - 2;
		for (int y = 0; y < ROWS; y++) {
			if (b & 2)
				memmove(&d[y][1], &d[y][0], COLS - 1);
			else
				memmove(&d[y][0], &d[y][1], COLS - 1);
		}
		for (int y = 0; y < ROWS; y++) {
			int i = (d[(y + ROWS - 1) % ROWS][next] >= ALIVE) << 2
				| (d[y][next] >= ALIVE) << 1
				| (d[(y + 1) % ROWS][next] >= ALIVE);
			d[y][edge] = (a >> i & 1) ^ (y == flip) ? 255 : 0;
		}
	}
}

static void op_mix(plane_t d, const plane_t s, int a, int b)
{
	EACH_CELL {
		int p = d[y][x], q = s[y][x];
		switch (a & 7) {
		case 0: p = q; break;
		case 1: p = p > q ? p : q; break;
		case 2: p = p < q ? p : q; break;
		case 3: p ^= q; break;
		case 4: p = p > q ? p - q : q - p; break;
		case 5: p = (p + q) / 2; break;
		case 6: p = clamp((q > 128 ? q - 128 : 128 - q) * (2 + (b & 3))); break;
		case 7: p = q >= b ? p : p / 2; break;
		}
		d[y][x] = p;
	}
}

static void op_blur(plane_t d, const plane_t s, int a)
{
	int keep = a & 7; // of 8 parts
	load(s, 0);
	EACH_CELL {
		const uint8_t *c = IN(y, x);
		int m = (sum8(c) + sum4(c) + 4 * *c) / 16;
		d[y][x] = (*c * keep + m * (8 - keep)) / 8;
	}
}

static void op_spark(plane_t d, int a, int b, uint32_t *rng)
{
	if (rng_below(rng, 256) >= 4 + (uint32_t)(a & 63))
		return;
	int x = rng_below(rng, COLS), y = rng_below(rng, ROWS);
	uint32_t bits = rng_next(rng);
	switch (b & 3) {
	case 0: bits = 1 << 4; break;                 // a dot
	case 1: bits = 0x1B; break;                   // 2 x 2
	case 2: break;                                // 9 random cells
	case 3:                                       // a line from edge to edge
		for (y = 0; y < ROWS; y++)
			d[y][x] = 255;
		return;
	}
	for (int i = 0; i < 9; i++)
		if (bits >> i & 1)
			d[(y + i / 3) % ROWS][(x + i % 3) % COLS] = 255;
}

static void op_mirror(plane_t d, int a)
{
	if (a % 3 != 1)
		for (int y = 0; y < ROWS; y++)
			for (int x = 0; x < COLS / 2; x++)
				d[y][COLS - 1 - x] = d[y][x];
	if (a % 3 != 0)
		for (int y = 0; y < ROWS / 2; y++)
			memcpy(d[ROWS - 1 - y], d[y], COLS);
}

// Slow waves of light that do not depend on any cell
static void op_swell(plane_t d, int a, int b, int t)
{
	int fx = 1 + (a & 3), fy = 1 + (a >> 2 & 3), kind = a >> 4 & 3;
	int speed = 1 + (b & 3), depth = 3 + (b >> 2 & 1);
	EACH_CELL {
		int cx = x - COLS / 2, cy = (y - ROWS / 2) * 3;
		int v;
		switch (kind) {
		case 0: v = sine[(x * fx + t * speed) & 63]
				+ sine[(y * fy * 3 - t) & 63]; break;
		case 1: v = 2 * sine[((cx * cx + cy * cy) / (12 * fx) - t * speed) & 63]; break;
		case 2: v = sine[(x * fx + y * fy * 2 + t * speed) & 63]
				+ sine[(x * fy - y * fx * 2 - t) & 63]; break;
		default: v = 2 * sine[(x * fx + (sine[(y * 6 + t * speed) & 63] >> 4)) & 63]; break;
		}
		v = 128 + v / 2;                      // 1 .. 255
		d[y][x] = (d[y][x] * (8 - depth) + v * depth) / 8;
	}
}

// Ants after Langton: turn by what the cell holds, change it, walk on.
// a: the turn for each of 4 states of a cell, b: ants and pace
static void op_ants(plane_t d, world_t *w, int a, int b)
{
	static const int8_t dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
	int ants = 1 + (b & 3) % ANTS, steps = 2 + (b >> 2 & 7);
	for (int i = 0; i < ants; i++) {
		int x = w->ant[i].x % COLS, y = w->ant[i].y % ROWS;
		int dir = w->ant[i].dir & 3;
		for (int n = 0; n < steps; n++) {
			int s = d[y][x] >> 6;
			dir = (dir + ((a >> (2 * s) & 3) < 2 ? 1 : 3)) & 3;
			d[y][x] = ((s + 1) & 3) * 64 + 63;
			if (((s + 1) & 3) == 0)
				d[y][x] = 0;
			x = (x + dx[dir] + COLS) % COLS;
			y = (y + dy[dir] + ROWS) % ROWS;
		}
		w->ant[i].x = x;
		w->ant[i].y = y;
		w->ant[i].dir = dir;
	}
}

static void op_cut(plane_t d, const plane_t s, int a, int b)
{
	int from = 30 + a % 180, to = from + 24 + (b & 127);
	EACH_CELL
		d[y][x] = s[y][x] >= from && s[y][x] < to ? 255 : d[y][x] / 2;
}

void world_soup(world_t *w)
{
	// Some cells in every plane, in clumps, so that there is structure
	for (int i = 0; i < PLANES; i++) {
		int density = 60 + rng_below(&w->rng, 60);
		for (int y = 0; y < ROWS; y++) {
			for (int x = 0; x < COLS; x++) {
				uint32_t r = rng_next(&w->rng);
				w->p[i][y][x] = (r >> 8 & 255) < density ? 255
							: r >> 18 & 127;
			}
		}
	}
	for (int i = 0; i < ANTS; i++) {
		uint32_t r = rng_next(&w->rng);
		w->ant[i].x = (r >> 4) % COLS;
		w->ant[i].y = (r >> 12) % ROWS;
		w->ant[i].dir = r >> 24 & 3;
	}
	w->still = 0;
}

void world_init(world_t *w, const genome_t *g, uint32_t seed)
{
	memset(w, 0, sizeof(*w));
	w->rng = hash32(g->seed, 2, seed);
	world_soup(w);
}

void world_touch(world_t *w, int x, int y)
{
	if (x >= 0 && x < COLS && y >= 0 && y < ROWS)
		w->p[0][y][x] = 255;
}

void world_step(world_t *w, const genome_t *g)
{
	for (int i = 0; i < CODE_LEN; i++) {
		const ins_t *c = &g->code[i];
		uint8_t (*d)[COLS] = w->p[INS_DST(c)];
		uint8_t (*s)[COLS] = w->p[INS_SRC(c)];
		switch (INS_OP(c)) {
		case OP_LIFE:   op_life(d, s, c->a, c->b, 0); break;
		case OP_GENS:   op_life(d, s, c->a, c->b, 1); break;
		case OP_DECAY:  op_decay(d, c->a); break;
		case OP_CYCLE:  op_cycle(d, c->a, c->b); break;
		case OP_WAVE:
			if (d != s)
				op_wave(d, s, c->a);
			break;
		case OP_REACT:  op_react(d, s, c->a, c->b); break;
		case OP_SHIFT:  op_shift(d, c->a, c->b, w->t); break;
		case OP_LINE:   op_line(d, c->a, c->b, &w->rng); break;
		case OP_MIX:    op_mix(d, s, c->a, c->b); break;
		case OP_BLUR:   op_blur(d, s, c->a); break;
		case OP_SPARK:  op_spark(d, c->a, c->b, &w->rng); break;
		case OP_MIRROR: op_mirror(d, c->a); break;
		case OP_SWELL:  op_swell(d, c->a, c->b, w->t); break;
		case OP_ANTS:   op_ants(d, w, c->a, c->b); break;
		case OP_CUT:    op_cut(d, s, c->a, c->b); break;
		}
	}
	w->t++;
}

/* Trying a world out */

void trial_begin(trial_t *t)
{
	memset(t, 0, sizeof(*t));
}

void trial_step(trial_t *t, world_t *w, const genome_t *g)
{
	uint32_t sum = 0, lit = 0, change = 0, moved = 0;
	world_step(w, g);

	// One of the four directions in turn is compared in each step
	static const int8_t dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
	int k = t->n & 3;
#define LAST(y, x) (t->last[y][(x) >> 1] >> ((x) & 1 ? 4 : 0) & 15)
	EACH_CELL {
		int v = w->p[0][y][x] >> 4;
		int was = LAST(y, x);
		int fx = (x + dx[k] + COLS) % COLS;
		int from = LAST((y + dy[k] + ROWS) % ROWS, fx);
		sum += v;
		lit += v >= 5;
		change += v > was + 2 || was > v + 2;
		moved += v > from + 2 || from > v + 2;
	}
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS / 2; x++)
			t->last[y][x] = w->p[0][y][2 * x] >> 4
						| (w->p[0][y][2 * x + 1] & 0xF0);
	int mean = sum * 256 / (ROWS * COLS * 15);
	if (++t->n > TRIAL_SKIP) {
		int swing = mean > t->last_mean ? mean - t->last_mean
						: t->last_mean - mean;
		if (swing > t->flash)
			t->flash = swing;
		t->lit += lit;
		t->change += change;
		t->moved[k] += moved;
		t->frozen += change < 2;
	}
	t->last_mean = mean;
}

void trial_end(const trial_t *t, vitals_t *v)
{
	int n = t->n > TRIAL_SKIP ? t->n - TRIAL_SKIP : 1;
	v->lit = t->lit * 256 / (n * ROWS * COLS);
	uint32_t least = t->change;
	for (int k = 0; k < 4; k++)
		if (t->n >= TRIAL_STEPS && t->moved[k] * 4 < least)
			least = t->moved[k] * 4;
	// Something that only moves is not still either
	if (least < t->change / 4)
		least = t->change / 4;
	v->change = least * 256 / (n * ROWS * COLS);
	v->flash = t->flash;
	v->frozen = t->frozen * 256 / n;
}

// How far x is inside lo .. hi, 100 inside and less the further out
static int within(int x, int lo, int hi, int slope)
{
	int off = x < lo ? (lo - x) * slope : x > hi ? x - hi : 0;
	return off > 100 ? 0 : 100 - off;
}

int vitals_score(const vitals_t *v)
{
	int s = within(v->lit, 16, 105, 6), k = within(v->change, 5, 50, 20);
	if (k < s)
		s = k;
	k = within(v->flash, 0, 26, 1) - (v->flash > 40 ? 60 : 0);
	if (k < s)
		s = k;
	k = within(v->frozen, 0, 30, 1);
	if (k < s)
		s = k;
	return s < 0 ? 0 : s;
}
