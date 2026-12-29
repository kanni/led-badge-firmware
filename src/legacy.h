#ifndef __LEGACY_H__
#define __LEGACY_H__

#include <stdint.h>

// Takes the next piece of a legacy upload: packets of 16 bytes over
// Bluetooth, up to 64 over USB. Returns 0 if the piece was accepted.
int legacy_rx(const uint8_t *data, uint16_t len);

// Called when an upload is complete and stored. May run in an interrupt.
void legacy_on_done(void (*cb)(void));

#endif
