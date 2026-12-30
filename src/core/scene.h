#ifndef __SCENE_H__
#define __SCENE_H__

#include "genome.h"

/*
 * Everything there is to see, frame by frame. The badge and the preview in
 * a browser run the same code; they only bring the genomes, the keys and a
 * display.
 */
#define FRAME_MS 50

enum { VIEW_HOME, VIEW_WORLD, VIEW_PET, VIEW_CARD, VIEW_STATS, VIEW_COUNT };

void scene_start(const genome_t *g, uint32_t rnd);
void scene_frame(canvas_t c);      // the next frame

void scene_view(int view);
void scene_next_view(void);        // KEY1
int scene_view_now(void);
void scene_search(int on);         // looking for somebody

// The two meet. own is the creature of this badge. The child replaces it.
void scene_meet(const genome_t *partner, uint32_t seed);
// A new wild creature takes the place of this one
void scene_wild(uint32_t seed);
int scene_busy(void);              // between a meeting and the end of a birth
const genome_t *scene_newborn(void); // once after each birth, else NULL
const genome_t *scene_genome(void);

// How many children this badge has had. It counts by itself; the badge
// brings the number back after a restart.
void scene_set_met(uint16_t n);
int scene_met(void);

#endif
