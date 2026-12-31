#ifndef __GENOME_H__
#define __GENOME_H__

#include <stdint.h>

#define COLS 44
#define ROWS 11

// A picture: one byte per LED, 0 .. 15
typedef uint8_t canvas_t[ROWS][COLS];

/*
 * All there is to know about a creature, 48 bytes. This is what goes over
 * the air and into flash. Every value of every byte is allowed: whoever
 * reads a gene takes it modulo what there is. A genome from a stranger can
 * therefore look odd, but it cannot do harm.
 */
#define GENOME_FORMAT 1
#define GENOME_SIZE   48
#define CODE_LEN      8

enum { // genes of the body
	B_SHAPE, B_WIDTH, B_HEIGHT, B_SKIN, B_SKIN_SEED, B_STYLE, B_EYES,
	B_EYE_GAP, B_MOUTH, B_EARS, B_ARMS, B_LEGS, B_TAIL, B_GAIT, B_MOOD,
	B_ENERGY, B_COUNT
};

// One instruction of the world program, see world.c
typedef struct {
	uint8_t op;    // bits 7-4 operation, 3-2 plane it changes, 1-0 plane it reads
	uint8_t a, b;  // parameters
} ins_t;

typedef struct {
	uint8_t format;
	uint8_t gen;       // meetings in the line of ancestors: 0 is a wild one
	uint8_t name[3];   // syllables
	uint8_t tempo;     // of the world
	uint8_t seed[2];   // of the first state of the world
	uint8_t body[B_COUNT];
	ins_t code[CODE_LEN];
} genome_t;

_Static_assert(sizeof(genome_t) == GENOME_SIZE, "genome_t has holes");

// A creature nobody has met yet. The same seed gives the same creature.
void genome_wild(genome_t *g, uint32_t seed);

// Up to 6 letters and a zero
#undef NAME_MAX // some systems have one for files
#define NAME_MAX 7
void genome_name(const genome_t *g, char *out);

// One of the many children two genomes can have. origin says for each
// instruction which parent it is from: 0, 1 or 2 for neither.
void genome_cross(genome_t *c, const genome_t *a, const genome_t *b,
			uint32_t *rng, uint8_t origin[CODE_LEN]);

#endif
