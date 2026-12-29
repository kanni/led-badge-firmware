#ifndef __KEYS_H__
#define __KEYS_H__

#include <stdint.h>

#define KEY1_SHORT    (1 << 0) // released before the long press time
#define KEY1_LONG     (1 << 1) // held for the long press time
#define KEY2_SHORT    (1 << 2)
#define KEY2_LONG     (1 << 3)
#define KEY2_RELEASED (1 << 4) // released after a long press

void keys_init(void);
// Called from the key interrupt whenever keys_take() has something new
void keys_on_event(void (*cb)(void));
uint8_t keys_take(void);

#endif
