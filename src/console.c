/*
 * The commands that come over USB and Bluetooth. A command is a line, and
 * so is its answer. The app in app/ is built on these: when an answer
 * changes, raise PROTO.
 */
#include <string.h>
#include "app.h"
#include "saved.h"
#include "core/mate.h"
#include "core/rng.h"
#include "core/scene.h"

#define PROTO 2

#ifndef VERSION
#define VERSION "?"
#endif

static char *put_s(char *p, const char *s)
{
	while (*s)
		*p++ = *s++;
	return p;
}

static char *put_n(char *p, const char *name, int32_t v)
{
	char d[10];
	int n = 0;
	p = put_s(p, name);
	uint32_t u = v < 0 ? -(uint32_t)v : (uint32_t)v;
	if (v < 0)
		*p++ = '-';
	do {
		d[n++] = '0' + u % 10;
		u /= 10;
	} while (u);
	while (n)
		*p++ = d[--n];
	return p;
}

// Not atoi(): it brings 600 bytes of RAM with it
static int number(const char *s)
{
	int n = 0;
	while (*s >= '0' && *s <= '9' && n < 10000)
		n = 10 * n + *s++ - '0';
	return n;
}

static char *put_genome(char *p, const genome_t *g)
{
	const uint8_t *b = (const uint8_t *)g;
	for (int i = 0; i < GENOME_SIZE; i++) {
		*p++ = "0123456789abcdef"[b[i] >> 4];
		*p++ = "0123456789abcdef"[b[i] & 15];
	}
	return p;
}

static char *status(char *p)
{
	app_status_t s;
	char name[NAME_MAX];
	app_status(&s);
	genome_name(scene_genome(), name);
	p = put_s(p, "pets " VERSION " ");
	p = put_s(p, name);
	p = put_n(p, " proto=", PROTO);
	p = put_n(p, " gen=", scene_genome()->gen);
	p = put_n(p, " met=", scene_met());
	p = put_n(p, " born=", saved_count());
	p = put_n(p, " view=", scene_view_now());
	p = put_n(p, " busy=", scene_busy());
	p = put_n(p, " looking=", app_searching());
	p = put_n(p, " radio=", s.radio);
	p = put_n(p, " link=", s.link);
	p = put_n(p, " heard=", s.heard);
	p = put_n(p, " errors=", s.errors);
	p = put_n(p, " nearest=", s.nearest);
	p = put_n(p, " late=", s.late);
	p = put_n(p, " batt=", s.batt);
	return put_n(p, " ramfree=", s.ram_free);
}

int console_run(char *line, char *out)
{
	char *p = out, *arg = line[0] && line[1] == ' ' ? line + 2 : "";
	int n = number(arg), idle = !scene_busy() && !app_searching();
	genome_t g;
	saved_info_t info;

	if (!strcmp(line, "reset")) {   // a whole word, not a slip of the finger
		if (idle) {
			app_awake();
			app_reset();
		}
		p = put_s(p, idle ? "ok, all is forgotten" : "busy");
	} else if (line[0] && line[1] && line[1] != ' ') {
		goto help;
	} else switch (line[0]) {
	case 's':
		p = status(p);
		break;
	case 'g':
		p = put_genome(p, scene_genome());
		break;
	case 'h': // the creature n births ago: its number, met at that time
		p = put_n(p, "h ", n);
		if (!saved_before(n, &g, &info)) {
			p = put_s(p, " -");
			break;
		}
		p = put_n(p, " ", info.number);
		p = put_n(p, " ", info.met);
		*p++ = ' ';
		p = put_genome(p, &g);
		break;
	case 'v':
		app_awake();
		if (idle)
			scene_next_view();
		p = put_n(p, "view=", scene_view_now());
		break;
	case 'm':
		app_awake();
		if (!scene_busy())
			app_search(!app_searching());
		p = put_n(p, "looking=", app_searching());
		break;

	// From here on they change the creature
	case 'n': case 'u': case 'b': case 'a': case 't':
		if (!idle) {
			p = put_s(p, "busy");
			break;
		}
		app_awake();
		if (line[0] == 'n') {    // a wild one, from a text or by chance
			scene_wild(*arg ? hash32(arg, strlen(arg), 0) : app_random());
		} else if (line[0] == 't') { // a child with a wild stranger
			genome_wild(&g, app_random());
			scene_meet(&g, app_random());
		} else if (line[0] == 'a') { // the same one, of generation n
			g = *scene_genome();
			g.gen = n > 255 ? 255 : n;
			saved_add(&g, scene_met());
			app_show(&g);
		} else {                 // back to the one of n births ago
			if (line[0] == 'u')
				n = 1;
			if (!saved_before(n, &g, &info)) {
				p = put_s(p, "there is none");
				break;
			}
			saved_add(&g, scene_met());
			app_show(&g);
		}
		p = put_s(p, "ok");
		break;
	default:
	help:
		p = put_s(p, "s status, g genome, h n history, n [text] new, u undo, "
			"b n back, a n age, t test mate, m mate, v view, reset");
	}
	p = put_s(p, "\r\n");
	return p - out;
}
