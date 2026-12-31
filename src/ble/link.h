#ifndef __LINK_H__
#define __LINK_H__

#include <stdint.h>

/*
 * The console over Bluetooth, as a serial port in the manner of Nordic's
 * UART service. Many terminal apps know it, and so does the app in app/.
 */
void link_init(void (*rx)(const uint8_t *data, int len));
void link_open(const char *name);        // a phone may connect from now on
int link_up(void);
void link_send(const char *text, int len); // text has to stay where it is
int link_sending(void);

#endif
