#ifndef __CLIPS_H__
#define __CLIPS_H__

#include <stdint.h>

/*
 * Animations in program flash, uploaded with the new protocol and played
 * from where they are stored. See docs/PROTOCOL.md for the format.
 *
 * Program flash (448 KiB):
 *   0x00000  firmware, at most 208 KiB (the linker script enforces it)
 *   0x34000  slot A  \  120 KiB each. One holds the container that plays,
 *   0x52000  slot B  /  the other one takes the next upload.
 *
 * A slot starts with 16 bytes written by the firmware when an upload is
 * complete and verified: "LBS1", a count that goes up with every upload,
 * the size of the container and its CRC-32. The container follows.
 */
#define CLIPS_BASE       0x34000
#define CLIPS_SLOT_SIZE  0x1E000
#define CLIPS_SLOT_HDR   16
#define CLIPS_MAX_SIZE   (CLIPS_SLOT_SIZE - CLIPS_SLOT_HDR)
#define CLIPS_MAX        16

#define CLIP_FRAME_1BPP  88   // 44 columns of 16 bit, little endian
#define CLIP_FRAME_4BPP  264  // 44 columns of 6 bytes, 4 bit per LED

// Status codes, as sent to the app
enum {
	CLIPS_OK = 0,
	CLIPS_BAD_ARG = 1,      // malformed command or container
	CLIPS_TOO_LARGE = 2,
	CLIPS_OUT_OF_ORDER = 3, // no upload begun, or not the expected offset
	CLIPS_BAD_CRC = 4,
	CLIPS_FLASH_ERROR = 5,
};

typedef struct {
	const uint8_t *frames; // in flash
	uint16_t count;
	uint16_t frame_ms;
	uint8_t bpp;           // 1 or 4
	uint8_t repeat;        // times it plays before the next one, at least 1
} clip_t;

void clips_load(void);
int clips_count(void);
const clip_t *clips_get(int i);

// An upload. It goes to the slot that is not played, and what is played
// stays untouched until clips_commit() has found the new one to be good.
int clips_begin(uint32_t size, uint32_t crc);
// Data must come in order. *expected is the offset the next piece must have.
int clips_data(uint32_t offs, const uint8_t *data, uint32_t len,
			uint32_t *expected);
int clips_commit(void);
void clips_abort(void);
// Bytes taken so far and in all, 0 if no upload is running
uint32_t clips_progress(uint32_t *total);

uint32_t crc32(uint32_t crc, const uint8_t *data, uint32_t len);

// For the console: how long the last erase of a block and the last write
// of a page took, in system clock cycles
extern uint32_t clips_erase_cycles, clips_write_cycles;

#endif
