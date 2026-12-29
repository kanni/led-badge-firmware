/*
 * Animations in program flash. See clips.h and docs/PROTOCOL.md.
 */
#include <string.h>
#include "hw.h"
#include "ISP583.h"
#include "clips.h"
#include "display.h"

#ifndef ROM_PTR // the host test puts the flash somewhere else
#define ROM_PTR(addr) ((const uint8_t *)(addr))
#define CYCLES() (R32_TMR1_COUNT)
#endif

#define PAGE   256
#define BLOCK  4096

static clip_t clips[CLIPS_MAX];
static uint8_t n_clips;
static uint8_t active = 0xFF;  // slot that is played, 0xFF: none
static uint32_t seq;           // count of the slot that is played

// The upload that is running
static __attribute__((aligned(4))) uint8_t page[PAGE];
static uint8_t target;
static uint32_t up_size;       // of the container, 0: no upload
static uint32_t up_crc;
static uint32_t up_pos;        // bytes of the container taken so far

uint32_t clips_erase_cycles, clips_write_cycles;

static uint32_t get32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t get16(const uint8_t *p)
{
	return p[0] | p[1] << 8;
}

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
}

// CRC-32 as in zlib: start with 0, feed the result back in to go on
uint32_t crc32(uint32_t crc, const uint8_t *data, uint32_t len)
{
	static const uint32_t table[16] = {
		0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC,
		0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
		0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
		0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C,
	};
	crc = ~crc;
	while (len--) {
		crc ^= *data++;
		crc = table[crc & 15] ^ (crc >> 4);
		crc = table[crc & 15] ^ (crc >> 4);
	}
	return ~crc;
}

/*
 * Container:
 *   0  "LBA1"
 *   4  version, 1
 *   5  number of clips, 1 .. 16
 *   6  0, 0
 *   8  12 bytes per clip: offset of its frames (32 bit, a multiple of 4),
 *      number of frames (16 bit), time per frame in ms (16 bit), bits per
 *      LED (1 or 4), repeats, 0, 0
 * Fills out[] if it is not NULL. Returns the number of clips, 0 if the
 * container is not valid.
 */
static int parse(const uint8_t *c, uint32_t size, clip_t *out)
{
	if (size < 8 + 12 || memcmp(c, "LBA1", 4) || c[4] != 1)
		return 0;
	int n = c[5];
	if (n < 1 || n > CLIPS_MAX || size < 8 + 12 * (uint32_t)n)
		return 0;

	for (int i = 0; i < n; i++) {
		const uint8_t *e = c + 8 + 12 * i;
		uint32_t offs = get32(e);
		uint32_t count = get16(e + 4), ms = get16(e + 6);
		uint32_t bpp = e[8];
		uint32_t frame = bpp == 1 ? CLIP_FRAME_1BPP : CLIP_FRAME_4BPP;
		if ((bpp != 1 && bpp != 4) || !count || !ms || (offs & 3)
					|| offs < 8 + 12 * (uint32_t)n || offs > size
					|| count * frame > size - offs)
			return 0;
		if (out) {
			out[i].frames = c + offs;
			out[i].count = count;
			out[i].frame_ms = ms;
			out[i].bpp = bpp;
			out[i].repeat = e[9] ? e[9] : 1;
		}
	}
	return n;
}

static uint32_t slot_addr(int slot)
{
	return CLIPS_BASE + slot * CLIPS_SLOT_SIZE;
}

// Size of the container in a slot, 0 if there is none
static uint32_t slot_valid(int slot)
{
	const uint8_t *h = ROM_PTR(slot_addr(slot));
	uint32_t size = get32(h + 8);
	if (memcmp(h, "LBS1", 4) || size > CLIPS_MAX_SIZE
				|| !parse(h + CLIPS_SLOT_HDR, size, NULL))
		return 0;
	return size;
}

void clips_load(void)
{
	n_clips = 0;
	active = 0xFF;
	seq = 0;
	for (int slot = 0; slot < 2; slot++) {
		if (!slot_valid(slot))
			continue;
		uint32_t s = get32(ROM_PTR(slot_addr(slot)) + 4);
		if (active == 0xFF || s > seq) {
			active = slot;
			seq = s;
		}
	}
	if (active != 0xFF) {
		const uint8_t *h = ROM_PTR(slot_addr(active));
		n_clips = parse(h + CLIPS_SLOT_HDR, get32(h + 8), clips);
	}
}

int clips_count(void)
{
	return n_clips;
}

const clip_t *clips_get(int i)
{
	return &clips[i];
}

uint32_t clips_progress(uint32_t *total)
{
	*total = up_size;
	return up_pos;
}

void clips_abort(void)
{
	up_size = 0;
	up_pos = 0;
}

int clips_begin(uint32_t size, uint32_t crc)
{
	clips_abort();
	if (size < 8 + 12)
		return CLIPS_BAD_ARG;
	if (size > CLIPS_MAX_SIZE)
		return CLIPS_TOO_LARGE;
	target = active == 0 ? 1 : 0;
	up_size = size;
	up_crc = crc;
	// The first page starts with the 16 bytes that are written last
	memset(page, 0xFF, sizeof(page));
	return CLIPS_OK;
}

// Writes the page that ends at, or holds, position end of the slot
static int flush(uint32_t end)
{
	uint32_t offs = (end - 1) & ~(PAGE - 1);
	uint32_t addr = slot_addr(target) + offs;
	int r = 0;

	disp_pause();
	if (offs % BLOCK == 0) {
		uint32_t t = CYCLES();
		r = FLASH_ROM_ERASE(addr, BLOCK);
		clips_erase_cycles = (CYCLES() - t) & 0x03FFFFFF;
	}
	if (!r) {
		uint32_t t = CYCLES();
		r = FLASH_ROM_WRITE(addr, page, PAGE);
		clips_write_cycles = (CYCLES() - t) & 0x03FFFFFF;
	}
	disp_resume();
	memset(page, 0xFF, sizeof(page));
	return r ? CLIPS_FLASH_ERROR : CLIPS_OK;
}

int clips_data(uint32_t offs, const uint8_t *data, uint32_t len,
			uint32_t *expected)
{
	*expected = up_pos;
	if (!up_size || offs != up_pos)
		return CLIPS_OUT_OF_ORDER;
	if (len > up_size - up_pos)
		return CLIPS_BAD_ARG;

	while (len) {
		uint32_t at = CLIPS_SLOT_HDR + up_pos; // position in the slot
		uint32_t n = PAGE - at % PAGE;
		if (n > len)
			n = len;
		memcpy(page + at % PAGE, data, n);
		data += n;
		len -= n;
		up_pos += n;
		*expected = up_pos;
		if ((at + n) % PAGE == 0) {
			int r = flush(at + n);
			if (r) {
				clips_abort();
				return r;
			}
		}
	}
	return CLIPS_OK;
}

int clips_commit(void)
{
	if (!up_size || up_pos != up_size) {
		clips_abort();
		return CLIPS_OUT_OF_ORDER;
	}
	uint32_t size = up_size, end = CLIPS_SLOT_HDR + size;
	clips_abort();

	if (end % PAGE && flush(end))
		return CLIPS_FLASH_ERROR;

	const uint8_t *slot = ROM_PTR(slot_addr(target));
	if (crc32(0, slot + CLIPS_SLOT_HDR, size) != up_crc)
		return CLIPS_BAD_CRC;
	if (!parse(slot + CLIPS_SLOT_HDR, size, NULL))
		return CLIPS_BAD_ARG;

	// Good. These 16 bytes make it the one that plays.
	__attribute__((aligned(4))) uint8_t hdr[CLIPS_SLOT_HDR];
	memcpy(hdr, "LBS1", 4);
	put32(hdr + 4, active == 0xFF ? 1 : seq + 1);
	put32(hdr + 8, size);
	put32(hdr + 12, up_crc);
	disp_pause();
	int r = FLASH_ROM_WRITE(slot_addr(target), hdr, sizeof(hdr));
	disp_resume();
	if (r)
		return CLIPS_FLASH_ERROR;

	clips_load();
	return active == target ? CLIPS_OK : CLIPS_FLASH_ERROR;
}
