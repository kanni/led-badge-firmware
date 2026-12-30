#ifndef __WORLD_H__
#define __WORLD_H__

#include "genome.h"

#define PLANES 4 // plane 0 is what is seen
#define ANTS   3

typedef struct {
	uint8_t p[PLANES][ROWS][COLS];
	struct { uint8_t x, y, dir; } ant[ANTS];
	uint32_t rng;
	uint16_t t;
	uint8_t still;   // steps in a row with hardly any change
} world_t;

enum {
	OP_NOP, OP_LIFE, OP_GENS, OP_DECAY, OP_CYCLE, OP_WAVE, OP_REACT,
	OP_SHIFT, OP_LINE, OP_MIX, OP_BLUR, OP_SPARK, OP_MIRROR, OP_SWELL,
	OP_ANTS, OP_CUT, OP_COUNT
};
#define INS_OP(i)  ((i)->op >> 4)
#define INS_DST(i) ((i)->op >> 2 & 3)
#define INS_SRC(i) ((i)->op & 3)
#define OPCODE(op, dst, src) ((op) << 4 | (dst) << 2 | (src))

// What a step of the world works in. Between two steps it is free: the badge
// draws its pictures in it, as RAM is short.
#define WORLD_PAD 2
extern uint8_t world_scratch[ROWS + 2 * WORLD_PAD][COLS + 2 * WORLD_PAD];

void world_init(world_t *w, const genome_t *g, uint32_t seed);
void world_step(world_t *w, const genome_t *g);
void world_soup(world_t *w);            // new random cells
void world_touch(world_t *w, int x, int y); // something stepped here

// What a world was like over a trial run, all in 1/256 of the LEDs
typedef struct {
	uint16_t lit;    // that are lit, on average
	uint16_t change; // that change visibly from step to step, on average,
	                 // apart from the picture moving as a whole
	uint16_t flash;  // largest swing of the brightness of the whole picture
	uint16_t frozen; // steps in which nothing changed, of 256
} vitals_t;

typedef struct {
	uint32_t lit, change;
	uint32_t moved[4];   // change against the picture before, moved by one
	uint16_t flash, frozen, n;
	int16_t last_mean;
	uint8_t last[ROWS][COLS / 2]; // the picture before, 4 bits per LED
} trial_t;

#define TRIAL_STEPS 96
#define TRIAL_SKIP  24 // the first ones do not count
void trial_begin(trial_t *t);
void trial_step(trial_t *t, world_t *w, const genome_t *g);
void trial_end(const trial_t *t, vitals_t *v);
int vitals_score(const vitals_t *v); // 0 .. 100, 60 and more is good

#endif
