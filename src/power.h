#ifndef __POWER_H__
#define __POWER_H__

#include <stdint.h>

void power_init(void);
void poweroff(void);
void poweroff_prepare(void);
extern uint8_t reset_keep;
void enter_bootloader(void);
// 1 if the last enter_bootloader() ended in this firmware again while KEY2
// was still held, so the bootloader was not reached that way
int bootloader_missed(void);
void enter_bootloader_legacy(void);

int batt_raw(void);
int batt_percent(void);
int charging(void);

#endif
