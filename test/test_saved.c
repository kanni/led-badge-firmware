/* The storage of creatures, on an array that behaves like flash, with power
 * cuts at every possible moment. */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include "../src/saved.h"

static uint8_t flash[0x8000];
static int cut = -1; // bytes until the power goes
static jmp_buf power;

void disp_pause(void) {}
void disp_resume(void) {}

static void tick(void)
{
	if (cut >= 0 && cut-- == 0)
		longjmp(power, 1);
}

uint32_t EEPROM_READ(uint32_t a, void *b, uint32_t n)
{
	assert(a + n <= sizeof(flash));
	memcpy(b, flash + a, n);
	return 0;
}

uint32_t EEPROM_WRITE(uint32_t a, void *b, uint32_t n)
{
	assert(a + n <= sizeof(flash) && a % 4 == 0 && n % 4 == 0);
	for (uint32_t i = 0; i < n; i++) {
		tick();
		assert(flash[a + i] == 0xFF);
		flash[a + i] = ((uint8_t *)b)[i];
	}
	return 0;
}

uint32_t EEPROM_ERASE(uint32_t a, uint32_t n)
{
	assert(a % 256 == 0 && n % 256 == 0 && a + n <= sizeof(flash));
	tick();
	memset(flash + a, 0xFF, n);
	return 0;
}

static genome_t make(int i)
{
	genome_t g;
	genome_wild(&g, i);
	return g;
}

int main(void)
{
	genome_t g, want;
	uint16_t met = 0;

	memset(flash, 0x5A, sizeof(flash)); // left over from another firmware
	assert(!saved_load(&g, &met));
	assert(saved_brightness() == 1);
	for (int i = 0; i < 100; i++) {
		g = make(i);
		saved_add(&g, i * 3);
		assert(saved_load(&g, &met));
		want = make(i);
		assert(met == i * 3);
		assert(!memcmp(&g, &want, sizeof(g)));
		for (int back = 1; back < SAVED_SLOTS; back++) {
			saved_info_t info;
			int there = saved_before(back, &g, &info);
			assert(there == (back <= i));
			want = make(i - back);
			assert(!there || !memcmp(&g, &want, sizeof(g)));
			assert(!there || (info.number == i - back + 1
						&& info.met == (i - back) * 3));
		}
	}
	for (int at = 0; at <= 65; at++) {
		genome_t old, new = make(1000 + at);
		saved_load(&old, &met);
		cut = at;
		if (!setjmp(power))
			saved_add(&new, 7);
		cut = -1;
		assert(saved_load(&g, &met));
		// The old one or the new one, never anything else
		assert(!memcmp(&g, &old, sizeof(g)) || !memcmp(&g, &new, sizeof(g)));
		assert(at < 65 || !memcmp(&g, &new, sizeof(g)));
	}
	saved_set_brightness(3);
	assert(saved_brightness() == 3 && saved_load(&g, &met));
	// A reset forgets everything. If the power goes, the newest one is
	// still there or nothing is, never an older one.
	for (int at = 0; at <= SAVED_SLOTS + 1; at++) {
		genome_t new = make(2000 + at);
		for (int i = 0; i < 40 - at; i++) {
			g = make(i);
			saved_add(&g, 1);
		}
		saved_add(&new, 9);
		cut = at;
		if (!setjmp(power))
			saved_reset();
		cut = -1;
		int there = saved_load(&g, &met);
		assert(there == (at <= SAVED_SLOTS));
		assert(!there || !memcmp(&g, &new, sizeof(g)));
		saved_reset();
		assert(!saved_count() && saved_brightness() == 1);
	}
	puts("saved: ok");
}
