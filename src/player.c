/*
 * Plays the stored messages.
 *
 *   mode 0  scroll left, one column per step
 *   mode 5  animation: frames of 48 columns, of which 44 are shown
 *   other   fixed: frames of 48 columns, each one held for a while
 *
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include "display.h"
#include "player.h"
#include "store.h"

#define MODE_SCROLL_LEFT 0
#define MODE_ANIMATION   5

#define FRAME_COLS       48 // a frame as it is stored: 6 blocks
#define ANIMATION_STEPS  5  // steps a frame of an animation is shown
#define FIXED_STEPS      LED_COLS

static uint8_t cur;       // message that is playing
static uint8_t pinned;    // do not go on to the next message
static uint32_t step;

void player_restart(void)
{
	cur = 0;
	pinned = 0;
	step = 0;
}

void player_next(void)
{
	int n = store_count();
	if (n < 2)
		return;
	if (!pinned) {
		pinned = 1;
		cur = 0;
	} else if (++cur >= n) {
		pinned = 0;
		cur = 0;
	}
	step = 0;
}

// Nothing stored: a dot that blinks once a second
static uint32_t idle_step(void)
{
	disp_clear();
	if (step++ & 1)
		fb[LED_COLS / 2] = 1 << (LED_ROWS / 2);
	return 500;
}

uint32_t player_step(void)
{
	uint16_t cols[LED_COLS];
	int n = store_count();

	if (n == 0)
		return idle_step();
	if (cur >= n)
		cur = 0;

	const msg_t *m = store_msg(cur);
	uint32_t steps;

	if (m->mode == MODE_SCROLL_LEFT) {
		steps = m->cols + LED_COLS;
		store_read_cols(m, (int)step - LED_COLS, LED_COLS, cols);
	} else {
		uint32_t hold = m->mode == MODE_ANIMATION ?
					ANIMATION_STEPS : FIXED_STEPS;
		uint32_t frames = (m->cols + FRAME_COLS - 1) / FRAME_COLS;
		steps = frames * hold;
		// A picture narrower than the display goes to the middle
		int x = m->cols < LED_COLS ? (LED_COLS - m->cols) / 2 : 0;
		store_read_cols(m, (step / hold) * FRAME_COLS - x, LED_COLS, cols);
	}

	for (int i = 0; i < LED_COLS; i++)
		fb[i] = cols[i];

	if (++step >= steps) {
		step = 0;
		if (!pinned && ++cur >= n)
			cur = 0;
	}

	// As in the FOSSASIA firmware: 200 ms at speed 0 down to 25 ms at speed 7
	return 200 - m->speed * 25;
}
