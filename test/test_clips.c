/*
 * Host test for the animations in program flash: upload, commit, what
 * happens when an upload goes wrong, and playing them.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ISP583.h"
#include "../src/clips.h"
#include "../src/player.h"
#include "../src/display.h"

uint16_t fb[LED_COLS];
extern int fake_rom_fail;
void disp_clear(void) { memset(fb, 0, sizeof(fb)); }
uint32_t TMOS_GetSystemClock(void) { return 0; }

static uint8_t box[CLIPS_MAX_SIZE + 64];
static uint32_t box_size;

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void put16(uint8_t *p, uint32_t v) { memcpy(p, &v, 2); }

static uint8_t pix(int clip, int frame, int i) { return clip * 71 + frame * 13 + i * 7 + 1; }

// A container of n clips, clip i with frames[i] frames
static void make(int n, const int *frames, const int *bpp, const int *ms, const int *repeat)
{
	memset(box, 0, sizeof(box));
	memcpy(box, "LBA1", 4);
	box[4] = 1;
	box[5] = n;
	uint32_t offs = (8 + 12 * n + 3) & ~3;
	for (int i = 0; i < n; i++) {
		uint8_t *e = box + 8 + 12 * i;
		int size = bpp[i] == 1 ? CLIP_FRAME_1BPP : CLIP_FRAME_4BPP;
		put32(e, offs);
		put16(e + 4, frames[i]);
		put16(e + 6, ms[i]);
		e[8] = bpp[i];
		e[9] = repeat[i];
		for (int f = 0; f < frames[i]; f++)
			for (int k = 0; k < size; k++)
				box[offs + f * size + k] = pix(i, f, k);
		offs += frames[i] * size;
	}
	box_size = offs;
}

// Sends the first bytes of the container in pieces of the given size
static int send(uint32_t bytes, uint32_t piece)
{
	uint32_t expected;
	for (uint32_t o = 0; o < bytes; o += piece) {
		uint32_t n = bytes - o < piece ? bytes - o : piece;
		int r = clips_data(o, box + o, n, &expected);
		if (r)
			return r;
		assert(expected == o + n);
	}
	return 0;
}

static int upload(uint32_t piece)
{
	int r = clips_begin(box_size, crc32(0, box, box_size));
	if (r)
		return r;
	r = send(box_size, piece);
	return r ? r : clips_commit();
}

static void expect(int clip, int frame, int bpp, int ms)
{
	frame_t f;
	player_step(&f);
	int size = bpp == 1 ? CLIP_FRAME_1BPP : CLIP_FRAME_4BPP;
	const uint8_t *p = f.px;
	assert(f.levels == (bpp == 4) && f.us == (uint32_t)ms * 1000);
	assert((uintptr_t)(p - fake_rom) % 4 == 0); // words can be read from it
	assert(p >= fake_rom + CLIPS_BASE && p < fake_rom + sizeof(fake_rom));
	for (int k = 0; k < size; k++)
		if (p[k] != pix(clip, frame, k)) {
			printf("FAIL clip %d frame %d byte %d\n", clip, frame, k);
			exit(1);
		}
}

int main(void)
{
	memset(fake_rom, 0xFF, sizeof(fake_rom));
	memset(fake_rom, 0x5A, CLIPS_BASE); // the firmware
	uint32_t expected;

	assert(crc32(0, (const uint8_t *)"123456789", 9) == 0xCBF43926);
	assert(crc32(crc32(0, (const uint8_t *)"1234", 4), (const uint8_t *)"56789", 5) == 0xCBF43926);

	clips_load();
	assert(clips_count() == 0);
	player_set_source(SOURCE_CLIPS);
	player_restart();
	frame_t f;
	player_step(&f);
	assert(f.px == fb && f.us == 500000); // the idle dot

	// Data without a begin
	assert(clips_data(0, box, 4, &expected) == CLIPS_OUT_OF_ORDER);
	assert(clips_commit() == CLIPS_OUT_OF_ORDER);

	// Two clips, sent in pieces of every awkward size
	int frames[] = { 5, 3 }, bpp[] = { 4, 1 }, ms[] = { 40, 250 }, rep[] = { 2, 0 };
	make(2, frames, bpp, ms, rep);
	static const uint32_t pieces[] = { 88, 1, 93, 15, 255, 256, 257, 4096, 5000 };
	for (int i = 0; i < 9; i++) {
		assert(upload(pieces[i]) == CLIPS_OK);
		assert(clips_count() == 2);
		// Slots take turns
		const uint8_t *slot = fake_rom + CLIPS_BASE + (i & 1 ? CLIPS_SLOT_SIZE : 0);
		assert(clips_get(0)->frames > slot && clips_get(0)->frames < slot + CLIPS_SLOT_SIZE);
	}
	player_restart();
	for (int loop = 0; loop < 2; loop++) {
		for (int r = 0; r < 2; r++)
			for (int fr = 0; fr < 5; fr++)
				expect(0, fr, 4, 40);
		for (int fr = 0; fr < 3; fr++)
			expect(1, fr, 1, 250);
	}
	// KEY1: the second clip only
	player_next();
	player_next();
	for (int fr = 0; fr < 7; fr++)
		expect(1, fr % 3, 1, 250);

	// It is still there after a restart
	clips_load();
	assert(clips_count() == 2 && clips_get(1)->frame_ms == 250);

	// What must leave the old one playing:
	int f1[] = { 7 }, b1[] = { 1 }, m1[] = { 20 }, r1[] = { 1 };
	make(1, f1, b1, m1, r1);
	// ... an upload that breaks off
	assert(clips_begin(box_size, crc32(0, box, box_size)) == CLIPS_OK);
	assert(send(300, 50) == CLIPS_OK);
	clips_abort();
	assert(clips_commit() == CLIPS_OUT_OF_ORDER);
	// ... a commit before everything is there
	assert(clips_begin(box_size, crc32(0, box, box_size)) == CLIPS_OK);
	assert(send(box_size - 1, 90) == CLIPS_OK);
	assert(clips_commit() == CLIPS_OUT_OF_ORDER);
	// ... a piece that is missing, and one that comes twice
	assert(clips_begin(box_size, crc32(0, box, box_size)) == CLIPS_OK);
	assert(send(180, 90) == CLIPS_OK);
	assert(clips_data(270, box + 270, 90, &expected) == CLIPS_OUT_OF_ORDER && expected == 180);
	assert(clips_data(90, box + 90, 90, &expected) == CLIPS_OUT_OF_ORDER && expected == 180);
	assert(clips_data(180, box + 180, box_size, &expected) == CLIPS_BAD_ARG); // too much
	clips_abort();
	// ... a wrong checksum
	assert(clips_begin(box_size, crc32(0, box, box_size) ^ 1) == CLIPS_OK);
	assert(send(box_size, 93) == CLIPS_OK);
	assert(clips_commit() == CLIPS_BAD_CRC);
	// ... a right checksum on something that is not a container
	box[5] = 0;
	assert(upload(93) == CLIPS_BAD_ARG);
	box[5] = 1;
	box[8 + 8] = 2; // 2 bits per LED
	assert(upload(93) == CLIPS_BAD_ARG);
	box[8 + 8] = 1;
	put16(box + 8 + 4, 8); // more frames than there is data
	assert(upload(93) == CLIPS_BAD_ARG);
	put16(box + 8 + 4, 7);
	// ... flash that fails
	assert(clips_begin(box_size, crc32(0, box, box_size)) == CLIPS_OK);
	fake_rom_fail = 1;
	assert(send(box_size, 93) == CLIPS_FLASH_ERROR);
	// ... and sizes that cannot be
	assert(clips_begin(CLIPS_MAX_SIZE + 1, 0) == CLIPS_TOO_LARGE);
	assert(clips_begin(8, 0) == CLIPS_BAD_ARG);

	clips_load();
	assert(clips_count() == 2 && clips_get(0)->count == 5);
	player_restart();
	expect(0, 0, 4, 40);

	// Now it goes through
	assert(upload(93) == CLIPS_OK);
	assert(clips_count() == 1 && clips_get(0)->count == 7);

	// The largest container there can be: 465 frames of 16 levels
	int fm[] = { (CLIPS_MAX_SIZE - 20) / CLIP_FRAME_4BPP }, bm[] = { 4 };
	make(1, fm, bm, m1, r1);
	assert(box_size <= CLIPS_MAX_SIZE && box_size + CLIP_FRAME_4BPP > CLIPS_MAX_SIZE);
	assert(upload(93) == CLIPS_OK);
	player_restart();
	for (int fr = 0; fr < fm[0]; fr++)
		expect(0, fr, 4, 20);
	expect(0, 0, 4, 20);
	// The firmware was not touched
	for (int i = 0; i < CLIPS_BASE; i++)
		assert(fake_rom[i] == 0x5A);

	printf("ok (largest: %d frames of 16 levels, %d of on/off)\n", fm[0],
				(CLIPS_MAX_SIZE - 20) / CLIP_FRAME_1BPP);
	return 0;
}
