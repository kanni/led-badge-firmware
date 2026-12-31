/*
 * A badge on a computer: the real console, storage and scene, with flash in
 * memory. Without arguments it tests the console. With "serve" it opens a
 * pseudo terminal, prints its name and answers there as a badge does over
 * USB, for trying out the app in app/ without a badge.
 */
#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <assert.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include "../src/app.h"
#include "../src/saved.h"
#include "../src/core/rng.h"
#include "../src/core/scene.h"

#define CHIP 20261231

static uint8_t flash[0x8000];
static uint32_t noise = 1;
static int searching;
static canvas_t canvas;

void disp_pause(void) {}
void disp_resume(void) {}
uint32_t EEPROM_READ(uint32_t a, void *b, uint32_t n) { memcpy(b, flash + a, n); return 0; }
uint32_t EEPROM_WRITE(uint32_t a, void *b, uint32_t n) { memcpy(flash + a, b, n); return 0; }
uint32_t EEPROM_ERASE(uint32_t a, uint32_t n) { memset(flash + a, 0xFF, n); return 0; }

void app_status(app_status_t *s)
{
	*s = (app_status_t) { .batt = 2900, .ram_free = 1000, .nearest = -48 };
}
void app_awake(void) {}
int app_searching(void) { return searching; }
void app_search(int on) { searching = on; scene_search(on); }
uint32_t app_random(void) { return rng_next(&noise); }
void app_show(const genome_t *g) { scene_start(g, noise); }

void app_reset(void)
{
	genome_t g;
	saved_reset();
	genome_wild(&g, CHIP);
	scene_set_met(0);
	scene_start(&g, noise);
	scene_wild(CHIP);
}

static void frame(void)
{
	scene_frame(canvas);
	const genome_t *child = scene_newborn();
	if (child)
		saved_add(child, scene_met());
}

static void settle(void)
{
	while (scene_busy())
		frame();
}

static char out[CONSOLE_OUT];

static const char *ask(const char *command)
{
	char line[64];
	strcpy(line, command);
	memset(out, '#', sizeof(out));
	int n = console_run(line, out);
	assert(n >= 2 && n < CONSOLE_OUT && !memcmp(out + n - 2, "\r\n", 2));
	out[n - 2] = 0;
	assert(!strpbrk(out, "\r\n#")); // one line
	return out;
}

static int has(const char *command, const char *want)
{
	return strstr(ask(command), want) != NULL;
}

static void test(void)
{
	char first[120], second[120];

	app_reset();
	assert(has("s", " born=0 ") && has("s", " busy=1 "));
	assert(has("n", "busy") && has("reset", "busy"));
	settle();
	assert(has("s", " proto=2 ") && has("s", " gen=0 met=0 born=1 "));
	strcpy(first, ask("h 0"));
	assert(!strncmp(first, "h 0 1 0 01", 10) && strlen(first) == 8 + 96);
	assert(!strcmp(ask("h 1"), "h 1 -"));

	for (int i = 1; i <= 40; i++) {
		assert(has("t", "ok"));
		settle();
	}
	assert(has("s", " gen=40 met=40 born=41 "));
	assert(!strncmp(ask("h 31"), "h 31 10 9 ", 10));
	assert(!strcmp(ask("h 32"), "h 32 -"));

	// Back to an ancestor, and that can be undone
	strcpy(first, ask("h 5"));
	strcpy(second, ask("g"));
	assert(has("b 5", "ok") && !strcmp(strrchr(first, ' ') + 1, ask("g")));
	assert(has("u", "ok") && !strcmp(second, ask("g")));

	assert(has("a 200", "ok") && has("s", " gen=200 "));
	assert(has("a 999", "ok") && has("s", " gen=255 "));
	assert(has("n Congress", "ok"));
	settle();
	strcpy(first, ask("g"));
	assert(has("n Congress", "ok"));
	settle();
	assert(!strcmp(first, ask("g")));

	assert(has("v", "view=0") && has("v", "view=1") && has("m", "looking=1") && has("t", "busy")
				&& has("m", "looking=0"));
	assert(has("r", "status") && has("rese", "status") && has("resets", "status")
				&& has("x", "status") && has(" ", "status"));

	// From scratch: the first creature of this very badge
	assert(has("reset", "ok") && has("s", " met=0 born=0 "));
	settle();
	assert(has("s", " gen=0 met=0 born=1 "));
	assert(!strcmp(ask("h 1"), "h 1 -"));

	// The longest answer there can be
	for (int i = 0; i < 33; i++)
		saved_add(scene_genome(), 9999);
	ask("h 31");
	puts("console: ok");
}

static void serve(void)
{
	int fd = posix_openpt(O_RDWR | O_NOCTTY), n = 0;
	struct termios raw;
	char line[64];

	assert(fd >= 0 && !grantpt(fd) && !unlockpt(fd));
	int keep = open(ptsname(fd), O_RDWR | O_NOCTTY); // or it hangs up
	assert(keep >= 0 && !tcgetattr(keep, &raw));
	cfmakeraw(&raw);
	tcsetattr(keep, TCSANOW, &raw);
	puts(ptsname(fd));
	fflush(stdout);
	app_reset();
	settle();
	for (;;) {
		struct pollfd p = { .fd = fd, .events = POLLIN };
		char c;
		while (poll(&p, 1, 0) > 0 && read(fd, &c, 1) == 1) {
			if (c != '\n' && c != '\r') {
				if (n < 63)
					line[n++] = c;
			} else if (n) {
				line[n] = 0;
				n = 0;
				int len = console_run(line, out);
				if (write(fd, out, len) != len)
					return;
			}
		}
		frame();
		usleep(FRAME_MS * 1000);
	}
}

int main(int argc, char **argv)
{
	memset(flash, 0xFF, sizeof(flash));
	if (argc > 1)
		serve();
	else
		test();
}
