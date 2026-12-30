#ifndef __RADIO_H__
#define __RADIO_H__

#include <stdint.h>

void radio_init(void);
// Sends ad() over and over, a new one every 100 ms, and gives hear() every
// advertisement of a device nearby.
void radio_start(int (*ad)(uint8_t *buf),
			void (*hear)(const uint8_t *data, int len, int rssi));
void radio_stop(void);
int radio_is_on(void);

// For the console
extern uint32_t radio_heard, radio_errors;

#endif
