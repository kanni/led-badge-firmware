/*
 * Receiver for the legacy upload ("wang" header, then 11 bytes per block of
 * 8 columns). See docs/PROTOCOL.md. The data goes straight to the spare slot of
 * the store while it comes in. What is on the badge stays there, and keeps
 * playing, until the upload is complete.
 *
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include <string.h>
#include "hw.h"
#include "CH58xBLE_LIB.h"
#include "legacy.h"
#include "store.h"
#include "display.h"

#define TIMEOUT (3 * 1600) // 3 s without data ends an upload, in 625 us

static __attribute__((aligned(4))) uint8_t header[STORE_HEADER];
static uint32_t pos;       // bytes taken so far, 0: waiting for a header
static uint32_t total;     // header and blocks, without padding
static uint32_t last_rx;
static void (*on_done)(void);

void legacy_on_done(void (*cb)(void))
{
	on_done = cb;
}

static int take(const uint8_t *data, uint32_t len)
{
	// Header first. It is kept in RAM and written when all blocks are in.
	if (pos < STORE_HEADER) {
		uint32_t n = STORE_HEADER - pos;
		if (n > len)
			n = len;
		memcpy(header + pos, data, n);
		pos += n;
		data += n;
		len -= n;

		if (pos < STORE_HEADER)
			return 0;
		uint32_t blocks = 0;
		for (int i = 0; i < STORE_MAX_MSGS; i++)
			blocks += (header[16 + 2 * i] << 8) | header[17 + 2 * i];
		total = STORE_HEADER + blocks * LED_ROWS;
		if (total > STORE_SLOT_SIZE)
			return -1; // does not fit
		store_begin();
	}

	// Blocks. The last piece may be padded beyond the end.
	if (pos + len > total)
		len = total - pos;
	if (len && store_write(pos, data, len))
		return -1;
	pos += len;

	if (pos >= total) {
		pos = 0;
		if (store_commit(header))
			return -1;
		if (on_done)
			on_done();
	}
	return 0;
}

int legacy_rx(const uint8_t *data, uint16_t len)
{
	uint32_t now = TMOS_GetSystemClock();
	int is_header = len >= 5 && !memcmp(data, "wang", 5);

	if (pos && now - last_rx > TIMEOUT)
		pos = 0;
	last_rx = now;

	// A header always starts a new upload, as the app may have given up on
	// the previous one
	if (is_header)
		pos = 0;
	else if (pos == 0)
		return -1;

	if (take(data, len)) {
		pos = 0;
		return -1;
	}
	return 0;
}
