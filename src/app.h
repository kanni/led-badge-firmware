#ifndef __APP_H__
#define __APP_H__

#include <stdint.h>

// From the Bluetooth stack to main.c
void app_ble_connected(void);
void app_ble_disconnected(void);
// A write to F057. Returns the status byte that is notified on F056.
uint8_t app_command(const uint8_t *val, uint16_t len);

#endif
