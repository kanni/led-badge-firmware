#ifndef __APP_H__
#define __APP_H__

#include "core/genome.h"

/*
 * What the console needs from the badge. main.c has the real thing,
 * test/badge_host.c one for a computer.
 */
typedef struct {
	int radio, link;        // mating radio on, phone connected
	uint32_t heard, errors; // advertisements, refused calls to the radio
	int nearest;            // signal of the nearest badge, dBm
	uint32_t late;          // frames
	int batt, ram_free;     // raw reading, bytes of stack never used
} app_status_t;

void app_status(app_status_t *s);
void app_awake(void);            // away from the charging screen
int app_searching(void);
void app_search(int on);
uint32_t app_random(void);
void app_show(const genome_t *g); // that one lives here from now on
void app_reset(void);            // forgets everything, as on the first day

/*
 * One command, without the end of the line. The answer is always one line
 * and ends with \r\n. Returns its length.
 */
#define CONSOLE_OUT 220
int console_run(char *line, char *out);

#endif
