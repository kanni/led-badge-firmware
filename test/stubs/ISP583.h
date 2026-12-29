#ifndef STUB_ISP_H
#define STUB_ISP_H
#include <stdint.h>
#define EEPROM_PAGE_SIZE 256
uint32_t EEPROM_READ(uint32_t addr, void *buf, uint32_t len);
uint32_t EEPROM_WRITE(uint32_t addr, void *buf, uint32_t len);
uint32_t EEPROM_ERASE(uint32_t addr, uint32_t len);
#endif
