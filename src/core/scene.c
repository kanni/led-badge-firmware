/*
 * The show: a creature at home, the search for another one, the meeting,
 * the egg, the birth.
 */
#include <string.h>
#include "scene.h"
#include "breed.h"
#include "pet.h"
#include "rng.h"
#include "world.h"

enum { LIVE, SEARCH, MEET, EGG, HATCH, NAMED };

#define MEET_FRAMES  90
#define EGG_MIN      50
#define HATCH_FRAMES 30
#define NAMED_FRAMES 80
#define TRIALS_PER_FRAME 8 // steps of the search for a child, about 1 ms each

static genome_t me, other;
static world_t world;       // the trials for a child run in here as well
static pet_t pet;
static uint8_t state, view, is_new;
static uint16_t t;          // frames in this state
static uint32_t rnd;
static uint8_t born;        // the search for the child is over
static uint8_t by_two;      // the one in the egg has parents
static uint16_t met;

static void go(int s)
{
	state = s;
	t = 0;
}

static void settle(const genome_t *g)
{
	me = *g;
	world_init(&world, &me, rng_next(&rnd));
	pet_init(&pet, rng_next(&rnd));
}

void scene_start(const genome_t *g, uint32_t r)
{
	rnd = r;
	view = VIEW_HOME;
	is_new = 0;
	settle(g);
	go(NAMED);
}

void scene_view(int v)
{
	view = v % VIEW_COUNT;
	if (view == VIEW_WORLD)
		world_soup(&world); // a new start every time
	if (view == VIEW_STATS)
		t = 0; // from the first page
	if (state == NAMED)
		go(LIVE);
}

void scene_next_view(void)
{
	// The name card at the start is not a view: after it comes the first
	scene_view(state == NAMED ? view : view + 1);
}

int scene_view_now(void)
{
	return view;
}

void scene_search(int on)
{
	if (on && (state == LIVE || state == NAMED))
		go(SEARCH);
	else if (!on && state == SEARCH)
		go(LIVE);
}

void scene_meet(const genome_t *partner, uint32_t seed)
{
	other = *partner;
	breed_begin(&me, &other, seed, &world);
	born = 0;
	by_two = 1;
	go(MEET);
}

void scene_wild(uint32_t seed)
{
	breed_begin_wild(seed, &world);
	born = 0;
	by_two = 0;
	go(EGG);
}

int scene_busy(void)
{
	return state == MEET || state == EGG || state == HATCH;
}

const genome_t *scene_newborn(void)
{
	if (!is_new)
		return NULL;
	is_new = 0;
	return &me;
}

const genome_t *scene_genome(void)
{
	return &me;
}

void scene_set_met(uint16_t n)
{
	met = n;
}

int scene_met(void)
{
	return met;
}

/* Drawing */

static void dot(canvas_t c, int x, int y, int v)
{
	if (x >= 0 && x < COLS && y >= 0 && y < ROWS && v > c[y][x])
		c[y][x] = v;
}

// A to Z in 3 x 5, a row is 3 bits, the top row comes first
static const uint16_t font[26] = {
	0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497,
	0x126A, 0x5BAD, 0x4927, 0x5FED, 0x6B6D, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD,
	0x388E, 0x7492, 0x5B6F, 0x5B6A, 0x5BFD, 0x5AAD, 0x5A92, 0x72A7,
};
static const uint16_t digits[10] = {
	0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7252, 0x7BEF, 0x7BCF,
};

static void glyph(canvas_t c, int x, int y, uint16_t bits, int v)
{
	for (int i = 0; i < 15; i++)
		if (bits >> (14 - i) & 1)
			dot(c, x + i % 3, y + i / 3, v);
}

// Capital letters, digits and + / . Returns the column after it.
static int text(canvas_t c, int x, int y, const char *s, int v)
{
	for (; *s; s++, x += 4)
		glyph(c, x, y, *s >= 'A' ? font[*s - 'A'] : *s >= '0' ? digits[*s - '0']
				: *s == '+' ? 0x05D0 : *s == '/' ? 0x12A4 : 0, v);
	return x;
}

static int digits_of(int n)
{
	return n > 999 ? 4 : n > 99 ? 3 : n > 9 ? 2 : 1;
}

static void number(canvas_t c, int x, int y, int n, int v)
{
	for (int i = digits_of(n) - 1; i >= 0; i--, n /= 10)
		glyph(c, x + 4 * i, y, digits[n % 10], v);
}

static void draw_name(canvas_t c, const genome_t *g, int x, int letters)
{
	char name[NAME_MAX];
	genome_name(g, name);
	if (letters < NAME_MAX - 1)
		name[letters] = 0;
	text(c, x, 0, name, 15);

	// Its generation below: a dot for each, or a number
	if (letters < NAME_MAX)
		return;
	if (g->gen > 8)
		number(c, x, 6, g->gen, 8);
	else
		for (int i = 0; i < g->gen; i++)
			dot(c, x + 2 * i, 8, 9);
}

// A word on the left and a number at the right edge
static void line_of(canvas_t c, int y, const char *word, int n, const char *after)
{
	text(c, 0, y, word, 9);
	int x = COLS + 1 - 4 * (digits_of(n) + (int)strlen(after));
	number(c, x, y, n, 15);
	text(c, x + 4 * digits_of(n), y, after, 15);
}

static void bar(canvas_t c, int y, const char *word, int n, int of)
{
	int x = text(c, 0, y, word, 9) + 1, w = COLS - x;
	for (int i = 0; i < w; i++)
		for (int r = 1; r < 4; r++)
			dot(c, x + i, y + r, i * of < n * w ? 13 : r == 2 ? 2 : 0);
}

#define PAGE_FRAMES 70
static void draw_stats(canvas_t c)
{
	int n = pet_oddities(&me);
	const uint8_t *b = (const uint8_t *)&me;

	switch (t / PAGE_FRAMES % 4) {
	case 0: // how old its line is, how many children this badge has had
		line_of(c, 0, "GEN", me.gen, me.gen == 255 ? "+" : "");
		line_of(c, 6, "MET", met, "");
		break;
	case 1: // oddities, and the generation that brings the next one
		line_of(c, 0, "WEIRD", n, "/5");
		if (n < ODD_MAX)
			line_of(c, 6, "NEXT", odd_from[n], "");
		else
			text(c, 0, 6, "FULL FREAK", 15);
		break;
	case 2: // its temper
		bar(c, 0, "PEP", (me.body[B_ENERGY] >> 5) + 1, 8);
		// what makes it hop, look around and dance, see pet.c
		bar(c, 6, "JOY", (me.body[B_MOOD] & 3) + (me.body[B_MOOD] >> 4 & 3) + 1, 7);
		break;
	case 3: // its genes: a column for each of the last 44 bytes
		for (int x = 0; x < COLS; x++) {
			int near = t % PAGE_FRAMES - x; // a light runs over them
			for (int y = 0; y < 8; y++)
				if (b[GENOME_SIZE - COLS + x] >> y & 1)
					dot(c, x, 1 + y, near >= 0 && near < 4 ? 15 : 7);
		}
		break;
	}
}

static void draw_world(canvas_t c, int full)
{
	for (int y = 0; y < ROWS; y++)
		for (int x = 0; x < COLS; x++) {
			int v = world.p[0][y][x] >> 4;
			c[y][x] = full ? v : v / 4; // up to 3 behind the pet
		}
}

static void draw_heart(canvas_t c, int x, int y, int v)
{
	static const uint8_t rows[4] = { 0x0A, 0x1F, 0x0E, 0x04 };
	for (int r = 0; r < 4; r++)
		for (int i = 0; i < 5; i++)
			if (rows[r] >> i & 1)
				dot(c, x + i - 2, y + r - 2, v);
}

static void draw_egg(canvas_t c, int cx, int cracks, int lean)
{
	static const uint8_t half[9] = { 1, 2, 3, 3, 4, 4, 4, 3, 2 };
	for (int r = 0; r < 9; r++) {
		int dx = r < 3 ? lean : 0;
		for (int x = -half[r]; x <= half[r]; x++) {
			int edge = x == -half[r] || x == half[r] || r == 0 || r == 8;
			// Marked by both parents
			uint8_t at[2] = { x < 0 ? -x : x, r };
			int spot = hash32(at, 2, me.body[B_SKIN_SEED] ^ other.body[B_SKIN_SEED]) % 5 == 0;
			dot(c, cx + x + dx, 1 + r, edge ? 9 : spot ? 7 : 3);
		}
	}
	static const int8_t crack[8] = { 0, 1, 0, -1, -2, -1, -2, -3 };
	for (int i = 0; i < cracks && i < 8; i++) {
		int y = 2 + i, x = cx + crack[i] + 1;
		if (y < ROWS)
			c[y][x] = 15;
	}
}

static void frame_search(canvas_t c)
{
	// Rings go out from the creature, one every 1.2 seconds
	pose_t p = { .facing = 1, .step = t / 4, .cheer = t / 12 & 1, .t = t };
	p.look = t / 20 % 4 == 0 ? -1 : t / 20 % 4 == 2 ? 1 : 0;
	int r = t % 24 + 3;
	for (int y = 0; y < ROWS; y++) {
		for (int x = 0; x < COLS; x++) {
			int dx = x - COLS / 2, dy = 2 * (y - 6);
			int d = dx * dx + dy * dy;
			if (d >= r * r && d < (r + 2) * (r + 2))
				c[y][x] = r < 10 ? 8 : r < 18 ? 5 : 3;
		}
	}
	pet_draw(c, &me, COLS / 2, ROWS - 1, &p);
}

static void frame_meet(canvas_t c)
{
	// From both sides to the middle, a short hello, hearts
	int gap = pet_half_width(&me) + pet_half_width(&other) + 6;
	int mine = COLS / 2 - gap / 2, theirs = mine + gap;
	int walk = t < 40 ? 40 - t : 0;
	pose_t a = { .facing = 1, .look = 1, .t = t }, b = { .facing = -1, .look = -1, .t = t };
	int hop = 0;

	if (walk) {
		a.step = b.step = t / 2;
	} else if (t < 80) {
		a.cheer = b.cheer = a.happy = b.happy = 1;
		a.step = b.step = t / 3;
		hop = t / 5 & 1;
	}
	int near = t >= 80 ? (t - 80) / 2 : 0; // and closer
	pet_draw(c, &other, theirs + walk * 5 / 8 - near, ROWS - 1 - !hop * (walk == 0), &b);
	pet_draw(c, &me, mine - walk * 5 / 8 + near, ROWS - 1 - hop, &a);
	if (t > 44) {
		int k = (t - 44) / 3;
		draw_heart(c, mine + pet_half_width(&me) + 3, 6 - (k < 4 ? k : 4),
					t & 8 ? 15 : 10);
	}
}

// Sparks that fly in to the middle (in = 1) or out from it
static void draw_sparks(canvas_t c, int in_, int k, int span)
{
	uint32_t s = 77;
	for (int i = 0; i < 18; i++) {
		int dx = (int)rng_below(&s, 45) - 22, dy = (int)rng_below(&s, 13) - 6;
		int f = in_ ? span - k : k;
		dot(c, COLS / 2 + dx * f / span, 5 + dy * f / span,
					in_ ? 5 + 8 * k / span : 13 - 11 * k / span);
	}
}

static void frame_egg(canvas_t c)
{
	int wobble = t > 24 && (t / 16 & 1) ? (t / 2 % 4 == 1) - (t / 2 % 4 == 3) : 0;
	draw_egg(c, COLS / 2, t > 40 ? (t - 40) / 8 : 0, wobble);
	if (t < 20)
		draw_sparks(c, 1, t, 20);
	if (born && t > EGG_MIN) {
		settle(breed_child());
		is_new = 1;
		view = VIEW_HOME; // whatever was on before
		if (by_two && met < 9999)
			met++;
		go(HATCH);
	}
}

static void frame_hatch(canvas_t c)
{
	pose_t p = { .facing = 1, .blink = t < 14, .cheer = t > 18, .happy = t > 18,
				.step = t / 3, .t = t };
	// It rises out of the shell
	int down = t < 12 ? (12 - t) / 2 : 0;
	pet_draw(c, &me, COLS / 2, ROWS - 1 + down, &p);
	draw_sparks(c, 0, t, HATCH_FRAMES);
	if (t + 1 >= HATCH_FRAMES)
		go(NAMED);
}

// The creature on the left and its name
static void draw_card(canvas_t c, int letters)
{
	int hw = pet_half_width(&me);
	pose_t p = pet.pose;
	p.facing = 1;
	p.home = 0;
	pet_draw(c, &me, hw + 3, ROWS - 1, &p);
	draw_name(c, &me, 2 * hw + 9 > 20 ? 20 : 2 * hw + 9, letters);
}

static void step_world(void)
{
	int every = 2 + me.tempo % 3; // 10, 7 or 5 steps a second
	if ((view == VIEW_HOME || view == VIEW_WORLD) && t % every == 0) {
		uint32_t before = hash32(world.p[0], sizeof(world.p[0]), 0);
		world_step(&world, &me);
		// A world that came to rest gets new cells
		if (hash32(world.p[0], sizeof(world.p[0]), 0) == before)
			world.still++;
		else if (world.still)
			world.still--;
		if (world.still > 12)
			world_soup(&world);
	}
}

static void frame_live(canvas_t c)
{
	pet_step(&pet, &me);
	pet.pose.home = view == VIEW_HOME;

	switch (view) {
	case VIEW_WORLD:
		draw_world(c, 1);
		break;
	case VIEW_CARD:
		draw_card(c, NAME_MAX);
		break;
	case VIEW_STATS:
		draw_stats(c);
		break;
	case VIEW_HOME:
		draw_world(c, 0);
		// Where it lands, the world takes notice
		if (pet.act == ACT_HOP && pet.up == 0)
			for (int i = -1; i <= 1; i++)
				world_touch(&world, pet.x / 8 + i, ROWS - 1);
		// fall through
	default:
		pet_show(c, &pet, &me);
	}
}

void scene_frame(canvas_t c)
{
	// First everything that runs a world, then the picture: on the badge
	// both use the same memory, see world_scratch
	if ((state == MEET || state == EGG) && !born)
		for (int i = 0; i < TRIALS_PER_FRAME && !born; i++)
			born = breed_step();
	if (state == LIVE)
		step_world();
	memset(c, 0, sizeof(canvas_t));

	int s = state;
	switch (s) {
	case LIVE:   frame_live(c); break;
	case SEARCH: frame_search(c); break;
	case MEET:   frame_meet(c); break;
	case EGG:    frame_egg(c); break;
	case HATCH:  frame_hatch(c); break;
	case NAMED:
		pet_step(&pet, &me);
		draw_card(c, t / 4);
		break;
	}
	if (state != s)
		return; // a new state starts at 0
	t++;
	if (s == MEET && t >= MEET_FRAMES)
		go(EGG);
	if (s == NAMED && t >= NAMED_FRAMES)
		go(LIVE);
}
