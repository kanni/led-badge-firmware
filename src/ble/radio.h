#ifndef __RADIO_H__
#define __RADIO_H__

#include <stdint.h>

void radio_init(void);
// Sends ad() over and over, a new one every 100 ms, and gives hear() every
// advertisement of a device nearby.
void radio_start(int (*ad)(uint8_t *buf),
			void (*hear)(const uint8_t *data, int len, int rssi));
// Lets a phone connect. name_ad: what it gets when it asks for more.
void radio_phone(int (*ad)(uint8_t *buf), uint8_t *name_ad, int len);
void radio_stop(void);
enum { RADIO_OFF, RADIO_MATE, RADIO_PHONE };
int radio_is_on(void);                   // which of these
int radio_settling(void);                // told to stop, not quite there yet
int radio_link(uint16_t *handle);        // 1: a phone is connected

// For the console
extern uint32_t radio_heard, radio_errors;

#endif
