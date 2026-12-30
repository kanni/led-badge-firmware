/*
 * The creature: put together from parts that its genes choose, and grown
 * bigger and more elaborate with every generation.
 *
 *   generation 0  small: a body, eyes, a mouth, ears, legs
 *              1  a pattern on its skin, arms
 *              2  a tail
 *              up to 6  it keeps growing
 *              from 10  it gets weird, see pet.h
 */
#include <string.h>
#include "pet.h"
#include "rng.h"

#define SW 21              // room for a sprite, its middle is SW / 2
#define SH 11
#define MID (SW / 2)
#define CLEAR 0xFF         // what is behind shows through
#define WINDOW 0xFE        // a hole in its body, onto its world

typedef struct {
	uint8_t px[SH][SW];
} sprite_t;

#define GENE(n, count) (g->body[n] % (count))

static int stage(const genome_t *g)
{
	return g->gen < 6 ? g->gen : 6;
}

const uint8_t odd_from[ODD_MAX] = { 10, 20, 50, 100, 200 };

int pet_oddities(const genome_t *g)
{
	int n = 0;
	while (n < ODD_MAX && g->gen >= odd_from[n])
		n++;
	return n;
}

int pet_oddity(const genome_t *g, int i)
{
	// Bits that these two genes have to spare. An odd step visits all 8.
	int first = g->body[B_TAIL] >> 2, step = (g->body[B_ARMS] >> 2 & 3) * 2 + 1;
	return (first + i * step) % ODD_POOL;
}

static int odd_mask(const genome_t *g)
{
	int m = 0;
	for (int i = pet_oddities(g); i--; )
		m |= 1 << pet_oddity(g, i);
	return m;
}

int pet_half_width(const genome_t *g)
{
	int hw = 3 + GENE(B_WIDTH, 2) * (stage(g) > 0) + stage(g) / 3;
	return hw > 5 ? 5 : hw;
}

static int body_height(const genome_t *g)
{
	int h = 5 + GENE(B_HEIGHT, 2) * (stage(g) > 0) + stage(g) / 4;
	return h > 7 ? 7 : h;
}

static const uint8_t ear_rows[8] = { 0, 1, 2, 2, 1, 2, 1, 2 };
static const uint8_t leg_rows[6] = { 1, 1, 2, 1, 1, 2 };

static int leg_height(const genome_t *g)
{
	int n = leg_rows[GENE(B_LEGS, 6)];
	return body_height(g) > 6 ? 1 : n; // leave a row to hop
}

int pet_height(const genome_t *g)
{
	int odd = odd_mask(g);
	int h = body_height(g) + leg_height(g) + (odd >> ODD_FLOAT & 1)
		+ (odd >> ODD_STALKS & 1 ? 2 : ear_rows[GENE(B_EARS, 8)]);
	return h > ROWS ? ROWS : h;
}

static void put(sprite_t *s, int x, int y, int v)
{
	if (x >= 0 && x < SW && y >= 0 && y < SH)
		s->px[y][x] = v;
}

static void both(sprite_t *s, int dx, int y, int v)
{
	put(s, MID - dx, y, v);
	put(s, MID + dx, y, v);
}

// Half the width of the body in row r of h
static int profile(int shape, int r, int h, int hw)
{
	int end = r < h - 1 - r ? r : h - 1 - r; // rows to the nearer end
	int w = hw;
	switch (shape) {
	case 0: w = hw - (end == 0) - (end == 0 && hw > 3); break;  // ball
	case 1: break;                                              // box
	case 2: w = hw - (r == 0) - (r == 0 && hw > 3); break;      // ghost
	case 3: w = 1 + (hw - 1) * (r + 1) / h; break;              // cone
	case 4: w = r <= h / 2 ? hw - (r == 0) : hw - 2; break;     // mushroom
	case 5: w = r < h / 2 ? hw - 1 : hw - (r == h - 1); break;  // pear
	case 6: w = hw - (r == 0 || r == h - 1) - (r == h / 2); break; // peanut
	case 7: w = hw - (r & 1); break;                            // shaggy
	}
	return w < 1 ? 1 : w;
}

static int skin(const genome_t *g, int dx, int r, int h)
{
	int ax = dx < 0 ? -dx : dx;
	if (stage(g) < 1)
		return 0;
	switch (GENE(B_SKIN, 7)) {
	case 1: return r & 1 ? -2 : 1;                      // bands
	case 2: return ax % 3 == 1 ? -2 : 1;                // stripes
	case 3: return r > h / 2 && ax < 2 ? 3 : 0;         // belly
	case 4: return (ax + r) & 1 ? -2 : 1;               // net
	case 5: return r * 5 / h - 2;                       // shade
	case 6: {                                           // spots, both sides alike
		uint8_t at[2] = { ax, r };
		return hash32(at, 2, g->body[B_SKIN_SEED]) % 3 ? 0 : 3;
	}
	}
	return 0;
}

// Up and down and back in 16 steps, -4 .. 4
static const int8_t swing[16] = { 0, 2, 3, 4, 4, 4, 3, 2, 0, -2, -3, -4, -4, -4, -3, -2 };

// The head comes off: all rows from cut up move up by one
static void lift(sprite_t *s, int cut)
{
	memmove(s->px[0], s->px[1], cut * SW);
	memset(s->px[cut], CLEAR, SW);
}

// Now and then a few rows slip sideways, like a bad picture
static void glitch(sprite_t *s, int t)
{
	uint8_t at[2] = { t / 64, t % 64 / 3 };
	if (at[1] >= 3)
		return;
	uint32_t r = hash32(at, 2, 5);
	for (int y = r % 6, end = y + 4; y < end; y++) {
		int by = r >> 8 & 1 ? 2 : -2;
		uint8_t old[SW];
		memcpy(old, s->px[y], SW);
		for (int x = 0; x < SW; x++)
			s->px[y][x] = x - by >= 0 && x - by < SW ? old[x - by] : CLEAR;
	}
}

static void build(sprite_t *s, const genome_t *g, const pose_t *p)
{
	int hw = pet_half_width(g), h = body_height(g), legs = leg_height(g);
	int shape = GENE(B_SHAPE, 8), style = GENE(B_STYLE, 3);
	int bottom = SH - 1 - legs, top = bottom - h + 1;
	int limb = 9;
	int odd = odd_mask(g), t = p->t;
#define HAS(what) (odd >> (what) & 1)

	memset(s, CLEAR, sizeof(*s));

	// Body
	for (int r = 0; r < h; r++) {
		int w = profile(shape, r, h, hw);
		int up = r ? profile(shape, r - 1, h, hw) : -1;
		int down = r < h - 1 ? profile(shape, r + 1, h, hw) : -1;
		for (int dx = -w; dx <= w; dx++) {
			int ax = dx < 0 ? -dx : dx;
			int edge = ax == w || ax > up || ax > down;
			int v;
			if (style == 0)          // one soft tone
				v = 6 + skin(g, dx, r, h);
			else if (style == 1)     // dim with a bright edge
				v = edge ? 10 : 4 + skin(g, dx, r, h);
			else                     // a line drawing
				v = edge ? 13 : skin(g, dx, r, h) > 0 ? 3 : skin(g, dx, r, h) < 0 ? 2 : 0;
			if (HAS(ODD_WINDOW))
				v = edge ? 11 : WINDOW;
			put(s, MID + dx, top + r, v < 0 ? 0 : v);
		}
	}

	// Ears and what else grows on heads
	int tw = profile(shape, 0, h, hw), y = top - 1;
	if (HAS(ODD_STALKS)) { // eyes on stalks instead, that sway
		int sway = swing[t / 5 & 15] / 4;
		both(s, 2, y, 6);
		int v = p->blink ? 6 : 15;
		for (int i = 2; i < 4; i++) {
			put(s, MID - i + sway, y - 1, v);
			put(s, MID + i + sway, y - 1, v);
		}
	} else switch (GENE(B_EARS, 8)) {
	case 1: both(s, tw, y, limb); break;                          // stubs
	case 2: both(s, tw, y, limb); both(s, tw + 1, y - 1, 13); break; // horns
	case 3: both(s, 1, y, limb); both(s, 1, y - 1, limb); break;  // rabbit
	case 4: put(s, MID, y, 14); break;                            // bobble
	case 5: put(s, MID, y, 6); put(s, MID, y - 1,                 // antenna
				p->step & 4 ? 15 : 9); break;
	case 6: both(s, 2, y, 12); put(s, MID, y, 12); break;         // crown
	case 7: both(s, tw > 1 ? tw - 1 : 1, y, 6);                   // feelers
		both(s, tw, y - 1, 13); break;
	}

	// Legs, in two phases while it walks
	int a = p->step >> 1 & 1;
	y = bottom + 1;
	switch (GENE(B_LEGS, 6)) {
	case 0: put(s, MID - 1 - a, y, limb); put(s, MID + 2 - a, y, limb); break;
	case 1: for (int i = -hw + 1; i < hw; i += 2)                 // many
			put(s, MID + i + a, y, limb);
		break;
	case 2: for (int i = 0; i < legs; i++)                        // long
			both(s, i && a ? 2 : 1, y + i, limb);
		break;
	case 3: both(s, hw - 1, y, a ? limb : 5);                     // wide feet
		both(s, hw > 2 ? hw - 2 : 1, y, limb); break;
	case 4: for (int i = 1 - hw; i < hw; i++)                     // a snail's foot
			put(s, MID + i, y, (i + p->step) & 3 ? 5 : 9);
		break;
	case 5: for (int i = 0; i < legs; i++)                        // tentacles
			for (int k = -2; k <= 2; k += 2)
				put(s, MID + k + ((i + a) & 1), y + i, limb - 2 * i);
		break;
	}

	// Arms
	int side = profile(shape, h / 2, h, hw) + 1;
	y = top + h / 2;
	if (HAS(ODD_ARMS)) { // three pairs that row
		for (int i = 0; i < 3; i++) {
			int row = top + 1 + 2 * i, up = swing[(t / 3 + 5 * i) & 15] / 3;
			int w = profile(shape, row - top < h ? row - top : h - 1, h, hw) + 1;
			both(s, w, row, limb);
			both(s, w + 1, row + up, limb);
			both(s, w + 2, row + up, limb);
		}
	} else if (stage(g) >= 1 || p->cheer) {
		int kind = GENE(B_ARMS, 4);
		if (p->cheer) {
			both(s, side, y - 1, limb);
			both(s, side + (p->step >> 1 & 1), y - 2, limb);
		} else if (kind == 1) {
			both(s, side, y, limb);
		} else if (kind == 2) {
			both(s, side, y, limb);
			both(s, side + 1, y + 1, limb);
		} else if (kind == 3) {
			put(s, MID - side, y + a, limb);
			put(s, MID + side, y + 1 - a, limb);
		}
	}

	// Tail
	if (stage(g) >= 2) {
		int kind = GENE(B_TAIL, 4), f = -p->facing, by = bottom;
		int w = profile(shape, h - 1, h, hw) + 1;
		if (kind)
			put(s, MID + f * w, by, limb);
		if (kind >= 2)
			put(s, MID + f * (w + 1), by - 1 + (kind == 3 && a), limb);
		if (kind == 3)
			put(s, MID + f * (w + 2), by - 2 + a, 13);
	}

	// A second head on the shoulder, with one eye that looks around
	if (HAS(ODD_HEAD)) {
		int f = -p->facing, x = MID + f * (hw + 3), y = top + (t / 10 & 1);
		for (int i = 0; i < 9; i++)
			put(s, x + i % 3 - 1, y + i / 3, 7);
		put(s, x, y + 1, t % 50 < 3 ? 3 : 15);
		put(s, x, y + 3, 6);
		put(s, x - f, y + 4, 6);
		put(s, x - 2 * f, y + 4, 6);
	}

	// Face
	int ey = top + (h > 5 ? 2 : 1), eye = 15; // bright on dark reads best
	int back = style == 0 ? 3 : style == 1 ? 2 : 0;
	int fw = profile(shape, ey - top, h, hw) - 1; // room for eyes
	int gap = 1 + GENE(B_EYE_GAP, 2);
	int look = p->look;
	if (gap > fw)
		gap = fw;
	if (gap < 1)
		gap = 1;
	if (gap + (look < 0 ? -look : look) > fw + 1)
		look = 0;
	// The skin must not blur the face
	for (int dx = -fw; dx <= fw; dx++)
		put(s, MID + dx, ey, back);
	int kind = GENE(B_EYES, 6);
	if (p->blink)
		eye = 6;
	if (HAS(ODD_STALKS)) {
		// They are up there
	} else if (kind == 2) {                                       // one eye
		put(s, MID + look, ey, eye);
		if (!p->blink && h > 4) {
			put(s, MID + look, ey + 1, eye);
			if (hw > 3) {
				put(s, MID + look + 1, ey, eye);
				put(s, MID + look + 1, ey + 1, eye);
				put(s, MID + look - 1, ey, eye);
				put(s, MID + look - 1, ey + 1, eye);
				put(s, MID + look, ey + 1, 0);
			}
		}
	} else {
		put(s, MID - gap + look, ey, eye);
		put(s, MID + gap + look, ey, eye);
		if (kind == 1 && !p->blink && h > 4) {                // tall eyes
			put(s, MID - gap + look, ey + 1, eye);
			put(s, MID + gap + look, ey + 1, eye);
		}
		if (kind == 3 && gap > 1)                             // three
			put(s, MID + look, ey, eye);
		if (kind == 4 && !p->blink && gap > 1 && fw > 2) {    // wide
			put(s, MID - gap - 1 + look, ey, eye);
			put(s, MID + gap + 1 + look, ey, eye);
		}
	}

	int my = ey + (h > 5 ? 3 : 2);
	if (my < bottom || (my == bottom && h > 4)) {
		int m = 12;
		if (p->happy) {
			both(s, 1, my, m);
			put(s, MID, my, m);
		} else {
			switch (GENE(B_MOUTH, 5)) {
			case 0: put(s, MID, my, m); break;
			case 1: both(s, 1, my, m); put(s, MID, my, m); break;
			case 2: both(s, 1, my, m); break;             // teeth
			case 3: put(s, MID, my, m); put(s, MID + 1, my, m); break;
			}
		}
	}

	// Eyes all over, each one blinks when it likes
	if (HAS(ODD_EYES)) {
		static const int8_t at[5][2] = { { -3, 2 }, { 3, 2 }, { 0, -1 }, { -2, 4 }, { 2, 4 } };
		for (int i = 0; i < 5; i++) {
			int row = ey - top + at[i][1];
			if (row >= 0 && row < h - 1 && (t + 23 * i) % 64 > 6)
				put(s, MID + at[i][0], top + row, 15);
		}
	}
	if (HAS(ODD_FLOAT) && t / 12 % 4) // it comes down for a moment
		lift(s, ey + 1);
	// A moon of its own, behind the body half of the time
	if (HAS(ODD_MOON)) {
		int a = t / 4 & 15, x = MID + swing[a] * 9 / 4, y = top + h / 2 + swing[(a + 4) & 15] / 2;
		for (int i = 0; i < 4; i++) {
			int mx = x + (i & 1), my = y + i / 2;
			if (mx >= 0 && mx < SW && my >= 0 && my < SH
					&& (a < 4 || a > 12 || s->px[my][mx] == CLEAR))
				s->px[my][mx] = 13;
		}
	}
	if (HAS(ODD_GLITCH))
		glitch(s, t);
}

void pet_draw(canvas_t c, const genome_t *g, int cx, int foot, const pose_t *p)
{
	sprite_t s;
	build(&s, g, p);

	// What is seen through its body, before the picture changes
	for (int y = 0; y < SH; y++) {
		for (int x = 0; x < SW; x++) {
			if (s.px[y][x] != WINDOW)
				continue;
			int px = cx + x - MID, py = foot + y - (SH - 1), v = 0;
			if (!p->home)            // a stream of its own
				v = (x * 5 + y * 3 + p->t / 4) % 8 < 3 ? 6 : 1;
			else if (px >= 0 && px < COLS && py >= 0 && py < ROWS)
				v = c[py][px] * 3;
			s.px[y][x] = v;
		}
	}

	for (int pass = 0; pass < 2; pass++) {
		for (int y = 0; y < SH; y++) {
			for (int x = 0; x < SW; x++) {
				if (s.px[y][x] == CLEAR)
					continue;
				int px = cx + x - MID, py = foot + y - (SH - 1);
				if (pass) {
					if (px >= 0 && px < COLS && py >= 0 && py < ROWS)
						c[py][px] = s.px[y][x];
					continue;
				}
				for (int ny = py - 1; ny <= py + 1; ny++)
					for (int nx = px - 1; nx <= px + 1; nx++)
						if (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS)
							c[ny][nx] = 0;
			}
		}
	}
}

/* What it does all day */

void pet_init(pet_t *p, uint32_t seed)
{
	memset(p, 0, sizeof(*p));
	p->rng = seed;
	p->x = COLS / 2 * 8;
	p->dir = 1;
	p->pose.facing = 1;
}

static void choose(pet_t *p, const genome_t *g)
{
	// Its temper: how much it likes each of the things it can do
	int energy = g->body[B_ENERGY] >> 5, mood = g->body[B_MOOD]; // 0 .. 7
	uint8_t weight[ACT_COUNT] = {
		[ACT_IDLE] = 6,
		[ACT_WALK] = 5 + energy,
		[ACT_HOP] = 1 + energy / 2 + (mood & 3),
		[ACT_LOOK] = 2 + (mood >> 2 & 3),
		[ACT_SLEEP] = energy < 3 ? 3 : 1,
		[ACT_DANCE] = 1 + (mood >> 4 & 3),
	};
	int sum = 0, act = 0;
	for (int i = 0; i < ACT_COUNT; i++)
		sum += weight[i];
	int r = rng_below(&p->rng, sum);
	while (r >= weight[act])
		r -= weight[act++];

	static const uint8_t frames[ACT_COUNT] = { 30, 50, 20, 40, 110, 48 };
	p->act = act;
	p->left = frames[act] + rng_below(&p->rng, frames[act]);
	if (act == ACT_WALK && rng_below(&p->rng, 2))
		p->dir = -p->dir;
	p->t = 0;
}

void pet_step(pet_t *p, const genome_t *g)
{
	pose_t *q = &p->pose;

	if (!p->left)
		choose(p, g);
	p->left--;
	p->t++;
	q->t++;
	q->look = 0;
	q->cheer = 0;
	q->happy = 0;
	p->up = 0;

	if (p->blink)
		p->blink--;
	else if (!rng_below(&p->rng, 70))
		p->blink = 3;
	q->blink = p->blink > 0;

	static const uint8_t arc[10] = { 1, 2, 2, 3, 3, 3, 2, 2, 1, 0 };
	switch (p->act) {
	case ACT_WALK: {
		int margin = (pet_half_width(g) + 2) * 8;
		p->x += p->dir * (2 + g->body[B_ENERGY] % 4);
		if (p->x < margin)
			p->dir = 1;
		if (p->x > COLS * 8 - margin)
			p->dir = -1;
		q->facing = p->dir;
		q->look = p->dir;
		if (!(p->t & 1))
			q->step++;
		if (GENE(B_GAIT, 3) == 1)        // bounces along
			p->up = arc[p->t % 10] / 2;
		break;
	}
	case ACT_HOP:
		p->up = arc[p->t % 10];
		q->happy = 1;
		q->cheer = p->up > 1;
		break;
	case ACT_LOOK:
		q->look = p->t / 14 % 4 == 0 ? -1 : p->t / 14 % 4 == 2 ? 1 : 0;
		break;
	case ACT_SLEEP:
		q->blink = 1;
		break;
	case ACT_DANCE:
		q->step = p->t / 3;
		q->facing = p->t / 12 & 1 ? 1 : -1;
		q->cheer = p->t / 6 & 1;
		q->happy = 1;
		p->up = p->t / 6 & 1;
		break;
	}
}

void pet_show(canvas_t c, const pet_t *p, const genome_t *g)
{
	int up = p->up, room = ROWS - pet_height(g);
	if (up > room + 1)
		up = room + 1;
	int cx = p->x / 8;
	pet_draw(c, g, cx, ROWS - 1 - up, &p->pose);

	if (p->act == ACT_SLEEP) { // a small z that rises and fades
		int k = p->t / 5 % 8, x = cx + pet_half_width(g) + 2, y = 5 - k / 2;
		static const uint8_t z[3] = { 7, 2, 7 };
		for (int r = 0; r < 3 && k < 7; r++)
			for (int i = 0; i < 3; i++)
				if ((z[r] >> i & 1) && x + i < COLS && y + r >= 0)
					c[y + r][x + i] = 9 - k;
	}
}
