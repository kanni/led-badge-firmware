/*
 * Data flash and program flash for the host tests: arrays that behave like
 * flash. A write can only clear bits, and the tests insist that every byte
 * is erased before it is written.
 */
#include <assert.h>
#include <string.h>
#include "ISP583.h"

uint8_t flash[0x8000];
uint8_t fake_rom[0x70000];
int fake_rom_fail; // makes the next write to program flash fail

void disp_pause(void) {}
void disp_resume(void) {}

uint32_t EEPROM_READ(uint32_t addr, void *buf, uint32_t len)
{
	assert(addr + len <= sizeof(flash));
	memcpy(buf, flash + addr, len);
	return 0;
}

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

uint32_t FLASH_ROM_ERASE(uint32_t addr, uint32_t len)
{
	assert(addr % 4096 == 0 && len % 4096 == 0);
	assert(addr >= 0x34000 && addr + len <= sizeof(fake_rom)); // not the firmware
	memset(fake_rom + addr, 0xFF, len);
	return 0;
}

uint32_t FLASH_ROM_WRITE(uint32_t addr, void *buf, uint32_t len)
{
	assert(addr % 4 == 0 && len % 4 == 0 && (uintptr_t)buf % 4 == 0);
	assert(addr >= 0x34000 && addr + len <= sizeof(fake_rom));
	if (fake_rom_fail) {
		fake_rom_fail = 0;
		return 1;
	}
	for (uint32_t i = 0; i < len; i++) {
		// A byte may be written again only where it leaves it as it is
		uint8_t v = ((uint8_t *)buf)[i];
		assert(fake_rom[addr + i] == 0xFF || v == 0xFF);
		fake_rom[addr + i] &= v;
	}
	return 0;
}
