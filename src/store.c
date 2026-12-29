/*
 * Messages in the legacy "wang" format, kept in data flash and played from
 * there. Nothing is copied to RAM except the columns that are on screen.
 *
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include <string.h>
#include "hw.h"
#include "ISP583.h"
#include "store.h"
#include "display.h"

#define ROW_BYTES LED_ROWS // one block: 8 columns, one byte per row

static msg_t msgs[STORE_MAX_MSGS];
static uint8_t n_msgs;
static uint8_t active = 0xFF;   // slot that is shown, 0xFF: none
static uint8_t target;          // slot that receives the upload
static uint16_t erased_to;      // upload: pages below this offset are erased

void flash_lock(void)
{
	PFIC_DisableIRQ(USB_IRQn);
}

void flash_unlock(void)
{
	PFIC_EnableIRQ(USB_IRQn);
}

static int slot_valid(int slot, uint8_t *hdr)
{
	EEPROM_READ(slot * STORE_SLOT_SIZE, hdr, STORE_HEADER);
	if (memcmp(hdr, "wang", 5))
		return 0;
	uint32_t blocks = 0;
	for (int i = 0; i < STORE_MAX_MSGS; i++)
		blocks += (hdr[16 + 2 * i] << 8) | hdr[17 + 2 * i];
	return STORE_HEADER + blocks * ROW_BYTES <= STORE_SLOT_SIZE;
}

void store_load(void)
{
	__attribute__((aligned(4))) uint8_t hdr[STORE_HEADER];

	n_msgs = 0;
	active = 0xFF;
	for (int slot = 0; slot < 2 && active == 0xFF; slot++)
		if (slot_valid(slot, hdr))
			active = slot;
	if (active == 0xFF)
		return;

	uint32_t addr = active * STORE_SLOT_SIZE + STORE_HEADER;
	for (int i = 0; i < STORE_MAX_MSGS; i++) {
		uint32_t blocks = (hdr[16 + 2 * i] << 8) | hdr[17 + 2 * i];
		if (blocks) {
			msgs[n_msgs].addr = addr;
			msgs[n_msgs].cols = blocks * 8;
			msgs[n_msgs].mode = hdr[8 + i] & 0x0F;
			msgs[n_msgs].speed = (hdr[8 + i] >> 4) & 0x07;
			n_msgs++;
		}
		addr += blocks * ROW_BYTES;
	}
}

int store_count(void)
{
	return n_msgs;
}

const msg_t *store_msg(int i)
{
	return &msgs[i];
}

void store_read_cols(const msg_t *m, int col, int n, uint16_t *out)
{
	__attribute__((aligned(4))) uint8_t blk[8 * ROW_BYTES];

	memset(out, 0, n * sizeof(*out));
	int i = 0;
	if (col < 0)
		i = -col;
	while (i < n && col + i < m->cols) {
		int first = (col + i) / 8;              // first block to read
		int last = (col + n - 1) / 8;
		if (last > first + 7)
			last = first + 7;
		if (last >= m->cols / 8)
			last = m->cols / 8 - 1;
		int cnt = last - first + 1;
		EEPROM_READ(m->addr + first * ROW_BYTES, blk, cnt * ROW_BYTES);

		int end = (last + 1) * 8;               // first column not read
		for (; i < n && col + i < end; i++) {
			const uint8_t *b = &blk[((col + i) / 8 - first) * ROW_BYTES];
			uint8_t mask = 0x80 >> ((col + i) & 7);
			uint16_t v = 0;
			for (int r = 0; r < LED_ROWS; r++)
				if (b[r] & mask)
					v |= 1 << r;
			out[i] = v;
		}
	}
}

void store_begin(void)
{
	target = active == 0 ? 1 : 0;
	erased_to = 0;
}

int store_write(uint32_t offs, const uint8_t *data, uint32_t len)
{
	if (offs + len > STORE_SLOT_SIZE)
		return -1;
	uint32_t base = target * STORE_SLOT_SIZE;
	int r = 0;
	disp_pause();
	while (!r && erased_to < offs + len) {
		r = EEPROM_ERASE(base + erased_to, EEPROM_PAGE_SIZE);
		erased_to += EEPROM_PAGE_SIZE;
	}
	if (!r)
		r = EEPROM_WRITE(base + offs, (void *)data, len);
	disp_resume();
	return r ? -1 : 0;
}

/*
 * The header goes in last: only then the slot counts as valid. After that
 * the header of the other slot is erased, so that one valid slot is left.
 */
int store_commit(const uint8_t *header)
{
	if (store_write(0, header, STORE_HEADER))
		return -1;
	disp_pause();
	EEPROM_ERASE((target ^ 1) * STORE_SLOT_SIZE, EEPROM_PAGE_SIZE);
	disp_resume();
	store_load();
	return 0;
}

/* Settings: 'L' 'B', brightness, ~brightness */

uint8_t settings_brightness(void)
{
	__attribute__((aligned(4))) uint8_t s[4];
	EEPROM_READ(SETTINGS_ADDR, s, 4);
	if (s[0] == 'L' && s[1] == 'B' && s[2] < BRIGHTNESS_LEVELS
				&& s[3] == (uint8_t)~s[2])
		return s[2];
	return BRIGHTNESS_LEVELS - 1;
}

void settings_save_brightness(uint8_t level)
{
	__attribute__((aligned(4))) uint8_t s[4] = { 'L', 'B', level, ~level };
	disp_pause();
	EEPROM_ERASE(SETTINGS_ADDR, EEPROM_PAGE_SIZE);
	EEPROM_WRITE(SETTINGS_ADDR, s, 4);
	disp_resume();
}
