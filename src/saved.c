#include <string.h>
#include "hw.h"
#include "ISP583.h"
#include "display.h"
#include "saved.h"
#include "core/rng.h"

#define MAGIC       0x54455032 // "2PET"
#define BRIGHT_ADDR 0x7E00
#define PAGE        256

typedef struct {
	uint32_t magic, number; // counts up with every creature
	genome_t g;
	uint32_t met;           // children this badge has had
	uint32_t check;         // hash of everything before it
} __attribute__((aligned(4))) record_t;

_Static_assert(sizeof(record_t) == 64, "record_t has holes");

static int newest = -1;         // slot
static uint32_t newest_number;

static int read_slot(int slot, record_t *r)
{
	EEPROM_READ(slot * PAGE, r, sizeof(*r));
	return r->magic == MAGIC && r->g.format == GENOME_FORMAT
		&& r->check == hash32(r, sizeof(*r) - 4, 0);
}

int saved_load(genome_t *g, uint16_t *met)
{
	record_t r;
	newest = -1;
	for (int i = 0; i < SAVED_SLOTS; i++) {
		if (read_slot(i, &r) && (newest < 0 || r.number > newest_number)) {
			newest = i;
			newest_number = r.number;
			*g = r.g;
			*met = r.met;
		}
	}
	return newest >= 0;
}

int saved_before(int back, genome_t *g, saved_info_t *info)
{
	record_t r;
	if (newest < 0 || back < 0 || back >= SAVED_SLOTS)
		return 0;
	int slot = (newest + SAVED_SLOTS - back) % SAVED_SLOTS;
	if (!read_slot(slot, &r) || r.number != newest_number - back)
		return 0;
	*g = r.g;
	info->number = r.number;
	info->met = r.met;
	return 1;
}

uint32_t saved_count(void)
{
	return newest < 0 ? 0 : newest_number;
}

void saved_reset(void)
{
	// The newest one last: if the power goes, it is still the one that is
	// there, or none is
	disp_pause();
	EEPROM_ERASE(BRIGHT_ADDR, PAGE);
	for (int i = 1; i <= SAVED_SLOTS; i++)
		EEPROM_ERASE((newest + i) % SAVED_SLOTS * PAGE, PAGE);
	disp_resume();
	newest = -1;
}

void saved_add(const genome_t *g, uint16_t met)
{
	record_t r = { .magic = MAGIC, .number = newest < 0 ? 1 : newest_number + 1, .g = *g,
			.met = met };
	int slot = (newest + 1) % SAVED_SLOTS;

	r.check = hash32(&r, sizeof(r) - 4, 0);
	disp_pause();
	EEPROM_ERASE(slot * PAGE, PAGE);
	EEPROM_WRITE(slot * PAGE, &r, sizeof(r));
	disp_resume();
	newest = slot;
	newest_number = r.number;
}

int saved_brightness(void)
{
	__attribute__((aligned(4))) uint8_t b[4];
	EEPROM_READ(BRIGHT_ADDR, b, 4);
	return b[0] == 0xB5 && b[1] < BRIGHTNESS_LEVELS ? b[1] : 1;
}

void saved_set_brightness(uint8_t level)
{
	__attribute__((aligned(4))) uint8_t b[4] = { 0xB5, level, 0xFF, 0xFF };
	disp_pause();
	EEPROM_ERASE(BRIGHT_ADDR, PAGE);
	EEPROM_WRITE(BRIGHT_ADDR, b, 4);
	disp_resume();
}
