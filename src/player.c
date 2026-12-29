/*
 * Plays what is stored: the clips of the new upload, frame by frame from
 * flash, or the messages of the legacy upload.
 *
 *   mode 0  scroll left, one column per step
 *   mode 5  animation: frames of 48 columns, of which 44 are shown, one
 *           frame per step
 *   other   fixed: frames of 48 columns, each one held for 44 steps
 *
 * The length of a step is that of the original firmware, which is what the
 * app shows in its preview: 3, 3.25, 5, 6, 7, 11.25, 18.75 and 37.5 steps a
 * second for the speeds 0 to 7 (1 to 8 in the app).
 *
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include "clips.h"
#include "display.h"
#include "player.h"
#include "store.h"

#define MODE_SCROLL_LEFT 0
#define MODE_ANIMATION   5

#define FRAME_COLS       48 // a frame as it is stored: 6 blocks
#define FIXED_STEPS      LED_COLS

// Microseconds per step
static const uint32_t step_us[8] = {
	333333, 307692, 200000, 166667, 142857, 88889, 53333, 26667
};

static uint8_t source;
static uint8_t cur;       // message or clip that is playing
static uint8_t pinned;    // do not go on to the next one
static uint32_t step;
static uint8_t rounds;    // times the clip has played

void player_set_source(int s)
{
	source = s;
}

void player_restart(void)
{
	cur = 0;
	pinned = 0;
	step = 0;
	rounds = 0;
}

static int count(void)
{
	return source == SOURCE_CLIPS ? clips_count() : store_count();
}

void player_next(void)
{
	int n = count();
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
	rounds = 0;
}

// Nothing stored: a dot that blinks once a second
static void idle_step(frame_t *f)
{
	disp_clear();
	if (step++ & 1)
		fb[LED_COLS / 2] = 1 << (LED_ROWS / 2);
	f->us = 500000;
}

static void clip_step(frame_t *f, int n)
{
	const clip_t *c = clips_get(cur);

	f->levels = c->bpp == 4;
	f->px = c->frames + step * (f->levels ? CLIP_FRAME_4BPP : CLIP_FRAME_1BPP);
	f->us = c->frame_ms * 1000;

	if (++step >= c->count) {
		step = 0;
		if (!pinned && ++rounds >= c->repeat) {
			rounds = 0;
			if (++cur >= n)
				cur = 0;
		}
	}
}

void player_step(frame_t *f)
{
	int n = count();

	f->px = fb;
	f->levels = 0;
	if (n == 0) {
		idle_step(f);
		return;
	}
	if (cur >= n)
		cur = 0;
	if (source == SOURCE_CLIPS) {
		clip_step(f, n);
		return;
	}

	uint16_t cols[LED_COLS];
	const msg_t *m = store_msg(cur);
	uint32_t steps;

	if (m->mode == MODE_SCROLL_LEFT) {
		steps = m->cols + LED_COLS;
		store_read_cols(m, (int)step - LED_COLS, LED_COLS, cols);
	} else {
		uint32_t hold = m->mode == MODE_ANIMATION ? 1 : FIXED_STEPS;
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

	f->us = step_us[m->speed];
}
