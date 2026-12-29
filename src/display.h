#ifndef __DISPLAY_H__
#define __DISPLAY_H__

#include <stdint.h>
#include "leddrv.h"

// One word per column, bit 0 is the top row
extern volatile uint16_t fb[LED_COLS];

void disp_init(void);
void disp_clear(void);
void disp_set_brightness(uint8_t level); // 0 .. BRIGHTNESS_LEVELS - 1

#endif
