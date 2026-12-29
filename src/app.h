#ifndef __APP_H__
#define __APP_H__

#include <stdint.h>

// From the Bluetooth stack to main.c
void app_ble_connected(void);
void app_ble_disconnected(void);
// A write to F057. Puts what is to be notified on F056 into reply, which
// has room for APP_REPLY_MAX bytes, and returns its length. 0: no answer.
#define APP_REPLY_MAX 20
#define APP_WRITE_MAX 93 // largest write: the ATT MTU of 96 less 3
int app_command(const uint8_t *val, uint16_t len, uint8_t *reply);

#endif
