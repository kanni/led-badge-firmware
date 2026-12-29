/*
 * Host test for the store, the legacy receiver and the player, with the data
 * flash simulated in RAM. Run with test/run.sh.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ISP583.h"
#include "../src/store.h"
#include "../src/legacy.h"
#include "../src/player.h"
#include "../src/display.h"

static uint8_t flash[0x8000];
static uint32_t now;
static int done;
volatile uint16_t fb[LED_COLS];

void disp_clear(void) { memset((void *)fb, 0, sizeof(fb)); }
uint32_t TMOS_GetSystemClock(void) { return now; }

uint32_t EEPROM_READ(uint32_t addr, void *buf, uint32_t len)
{
	assert(addr + len <= sizeof(flash));
	memcpy(buf, flash + addr, len);
	return 0;
}

// Flash can only clear bits
uint32_t EEPROM_WRITE(uint32_t addr, void *buf, uint32_t len)
{
	assert(addr + len <= sizeof(flash));
	for (uint32_t i = 0; i < len; i++) {
		assert(flash[addr + i] == 0xFF); // every byte is written once
		flash[addr + i] &= ((uint8_t *)buf)[i];
	}
	return 0;
}

uint32_t EEPROM_ERASE(uint32_t addr, uint32_t len)
{
	assert(addr % EEPROM_PAGE_SIZE == 0 && len % EEPROM_PAGE_SIZE == 0);
	assert(addr + len <= sizeof(flash));
	memset(flash + addr, 0xFF, len);
	return 0;
}

static void on_done(void) { done++; }

/* An upload as the app builds it */
static uint8_t up[0x8000];
static uint32_t up_len;
static int up_msgs;

static void up_start(void)
{
	memset(up, 0, sizeof(up));
	memcpy(up, "wang", 4);
	up_len = 64;
	up_msgs = 0;
}

// cols must be a multiple of 8
static void up_add(const uint16_t *cols, int n, int mode, int speed)
{
	assert(n % 8 == 0);
	up[8 + up_msgs] = speed << 4 | mode;
	up[16 + 2 * up_msgs] = (n / 8) >> 8;
	up[17 + 2 * up_msgs] = (n / 8) & 255;
	for (int b = 0; b < n / 8; b++)
		for (int r = 0; r < 11; r++) {
			uint8_t v = 0;
			for (int k = 0; k < 8; k++)
				if (cols[b * 8 + k] >> r & 1)
					v |= 0x80 >> k;
			up[up_len++] = v;
		}
	up_msgs++;
}

// Sends the first n packets of 16 bytes, all of them if n < 0
static int up_send(int n)
{
	int r = 0;
	uint32_t padded = (up_len + 15) / 16 * 16;
	for (uint32_t o = 0; o < padded && n--; o += 16)
		r |= legacy_rx(up + o, 16);
	return r;
}

static uint16_t pix(int msg, int col) { return (msg * 977 + col * 31 + 1) & 0x7FF; }

static void expect_frame(int msg, int first_col, int total)
{
	for (int i = 0; i < LED_COLS; i++) {
		int c = first_col + i;
		uint16_t want = (c >= 0 && c < total) ? pix(msg, c) : 0;
		if (fb[i] != want) {
			printf("FAIL msg %d col %d (screen %d): %03x, want %03x\n",
						msg, c, i, fb[i], want);
			exit(1);
		}
	}
}

int main(void)
{
	static uint16_t a[48 * 300], b[48 * 4], t[160];
	memset(flash, 0xFF, sizeof(flash));
	legacy_on_done(on_done);

	// Nothing stored: the idle dot
	store_load();
	assert(store_count() == 0);
	player_restart();
	assert(player_step() == 500);

	// An animation of 10 frames at speed 8 and its guard message
	for (int i = 0; i < 480; i++) a[i] = pix(0, i);
	for (int i = 0; i < 192; i++) b[i] = pix(1, i);
	up_start();
	up_add(a, 480, 5, 7);
	up_add(b, 192, 5, 7);
	assert(up_send(-1) == 0 && done == 1);
	assert(store_count() == 2);
	assert(!memcmp(flash, "wang", 5));          // went to slot A
	player_restart();
	for (int loop = 0; loop < 2; loop++) {
		for (int f = 0; f < 10; f++)
			for (int s = 0; s < 5; s++) {
				assert(player_step() == 25);
				expect_frame(0, f * 48, 480);
			}
		for (int f = 0; f < 4; f++)
			for (int s = 0; s < 5; s++) {
				player_step();
				expect_frame(1, f * 48, 192);
			}
	}

	// KEY1: stay on message 0, then on message 1, then all again
	player_next();
	for (int s = 0; s < 10 * 5 + 1; s++) player_step();
	expect_frame(0, 0, 480);
	player_next();
	player_step();
	expect_frame(1, 0, 192);
	player_next();
	player_step();
	expect_frame(0, 0, 480);

	// An upload that breaks off leaves everything as it was
	for (int i = 0; i < 160; i++) t[i] = pix(2, i);
	up_start();
	up_add(t, 160, 0, 3);
	assert(up_send(10) == 0 && done == 1);
	store_load();
	assert(store_count() == 2 && store_msg(0)->cols == 480);
	// ... and data without a header is refused after the timeout
	now += 4 * 1600;
	assert(legacy_rx(up + 160, 16) != 0);

	// Scrolling text. It goes to slot B, and slot A is given up.
	assert(up_send(-1) == 0 && done == 2);
	assert(store_count() == 1 && store_msg(0)->mode == 0);
	assert(!memcmp(flash + STORE_SLOT_SIZE, "wang", 5) && flash[0] == 0xFF);
	player_restart();
	for (int s = 0; s < 160 + 44; s++) {
		assert(player_step() == 200 - 3 * 25);
		expect_frame(2, s - 44, 160);
	}
	player_step();
	expect_frame(2, -44, 160);                  // starts again

	// The next upload goes to slot A again. A still picture of 2 frames.
	up_start();
	up_add(a, 96, 4, 0);
	assert(up_send(-1) == 0 && done == 3);
	assert(!memcmp(flash, "wang", 5) && flash[STORE_SLOT_SIZE] == 0xFF);
	player_restart();
	for (int s = 0; s < 44; s++) { player_step(); expect_frame(0, 0, 96); }
	for (int s = 0; s < 44; s++) { player_step(); expect_frame(0, 48, 96); }

	// A picture narrower than the display is centred
	up_start();
	up_add(a, 16, 4, 0);
	assert(up_send(-1) == 0 && done == 4);
	player_restart();
	player_step();
	expect_frame(0, -14, 16);

	// The largest upload that fits, and one block more, which is refused
	int max_blocks = (STORE_SLOT_SIZE - 64) / 11;
	for (int i = 0; i < 48 * 300; i++) a[i] = pix(0, i);
	up_start();
	up_add(a, max_blocks * 8, 5, 4);
	assert(up_send(-1) == 0 && done == 5);
	assert(store_msg(0)->cols == max_blocks * 8);
	player_restart();
	int frames = (max_blocks * 8 + 47) / 48;
	for (int s = 0; s < (frames - 1) * 5 + 1; s++) player_step();
	expect_frame(0, (frames - 1) * 48, max_blocks * 8);
	up_start();
	up_add(a, (max_blocks + 1) * 8, 5, 4);
	assert(up_send(-1) != 0 && done == 5);
	store_load();
	assert(store_msg(0)->cols == max_blocks * 8);

	// Settings
	assert(settings_brightness() == 3);
	settings_save_brightness(1);
	assert(settings_brightness() == 1);

	printf("ok\n");
	return 0;
}
