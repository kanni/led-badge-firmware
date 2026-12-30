#ifndef __PET_H__
#define __PET_H__

#include "genome.h"

typedef struct {
	int8_t look;     // where the eyes go: -1, 0, 1
	uint8_t blink;   // eyes closed
	uint8_t step;    // phase of legs and arms, counts up while it walks
	int8_t facing;   // -1 or 1, the tail is on the other side
	uint8_t cheer;   // arms up
	uint8_t happy;   // mouth open
} pose_t;

// Draws a creature standing on row foot, its middle at column cx. A dark
// line is kept around it, so that it stands out from what is behind.
void pet_draw(canvas_t c, const genome_t *g, int cx, int foot, const pose_t *p);
int pet_half_width(const genome_t *g);
int pet_height(const genome_t *g);

// A creature that lives: what it does and where it is
typedef struct {
	uint32_t rng;
	int16_t x;        // of its middle, in 1/8 columns
	int8_t dir;
	uint8_t act, left; // what it does, for how many more frames
	uint8_t up;       // how high above the ground
	uint8_t blink;
	uint16_t t;
	pose_t pose;
} pet_t;

enum { ACT_IDLE, ACT_WALK, ACT_HOP, ACT_LOOK, ACT_SLEEP, ACT_DANCE, ACT_COUNT };

void pet_init(pet_t *p, uint32_t seed);
void pet_step(pet_t *p, const genome_t *g);  // one frame, 20 a second
void pet_show(canvas_t c, const pet_t *p, const genome_t *g);

#endif
