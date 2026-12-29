#ifndef STUB_ISP_H
#define STUB_ISP_H
#include <stdint.h>
#define EEPROM_PAGE_SIZE 256
uint32_t EEPROM_READ(uint32_t addr, void *buf, uint32_t len);
uint32_t EEPROM_WRITE(uint32_t addr, void *buf, uint32_t len);
uint32_t EEPROM_ERASE(uint32_t addr, uint32_t len);

// Program flash is an array in the test
extern uint8_t fake_rom[0x70000];
#define ROM_PTR(addr) ((const uint8_t *)fake_rom + (addr))
#define CYCLES() 0u
uint32_t FLASH_ROM_ERASE(uint32_t addr, uint32_t len);
uint32_t FLASH_ROM_WRITE(uint32_t addr, void *buf, uint32_t len);
#endif
