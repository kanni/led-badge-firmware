#ifndef __PLAYER_H__
#define __PLAYER_H__

#include <stdint.h>

// Starts with the first stored message, playing all of them in turn
void player_restart(void);
// KEY1: stay on the first message, the second ..., then all in turn again
void player_next(void);
// Draws the next step. Returns the time until the step after it, in ms.
uint32_t player_step(void);

#endif
