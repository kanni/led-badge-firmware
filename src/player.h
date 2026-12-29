#ifndef __PLAYER_H__
#define __PLAYER_H__

#include <stdint.h>

enum { SOURCE_MESSAGES, SOURCE_CLIPS };

typedef struct {
	const void *px;   // for disp_show_px()
	uint8_t levels;
	uint32_t us;      // how long it is shown
} frame_t;

// What is played: the messages of the legacy upload or the clips of the new
// one. Whatever was uploaded last.
void player_set_source(int source);
// Starts with the first message or clip, playing all of them in turn
void player_restart(void);
// KEY1: stay on the first one, the second ..., then all in turn again
void player_next(void);
// The next step
void player_step(frame_t *f);

#endif
