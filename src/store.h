#ifndef __STORE_H__
#define __STORE_H__

#include <stdint.h>

/*
 * Data flash (32 KiB):
 *   0x0000  slot A  \  one of them holds the messages of the last complete
 *   0x3F00  slot B  /  legacy upload, the other one receives the next upload
 *   0x7E00  unused
 *   0x7F00  settings
 */
#define STORE_SLOT_SIZE  0x3F00
#define STORE_HEADER     64
#define STORE_MAX_MSGS   8
#define SETTINGS_ADDR    0x7F00

typedef struct {
	uint32_t addr;   // of the first block, in data flash
	uint16_t cols;   // width in columns, a multiple of 8
	uint8_t mode;    // low nibble of the legacy mode byte
	uint8_t speed;   // 0 .. 7, the stored value. The app shows it as 1 .. 8.
} msg_t;

// Flash is written from the main loop and from the USB interrupt. Hold this
// around every flash call in the main loop.
void flash_lock(void);
void flash_unlock(void);

void store_load(void);
int store_count(void);
const msg_t *store_msg(int i);
// Columns col .. col + n - 1 of a message. Columns outside of it are dark.
void store_read_cols(const msg_t *m, int col, int n, uint16_t *out);

// Receiving an upload. It goes to the slot that is not shown.
void store_begin(void);
int store_write(uint32_t offs, const uint8_t *data, uint32_t len);
int store_commit(const uint8_t *header);

// Settings that outlast a restart
typedef struct {
	uint8_t brightness; // 0 .. 3
	uint8_t source;     // SOURCE_... of player.h: what was uploaded last
} settings_t;

void settings_load(settings_t *s);
void settings_save(const settings_t *s);

#endif
