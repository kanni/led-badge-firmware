/*
 * The advertisement, 31 bytes:
 *    0      30, the length of what follows
 *    1      FF, manufacturer specific data
 *    2 - 3  FFFF, the company number for tests
 *    4      magic
 *    5      version of the genome and of the way children are made. Badges
 *           with different versions would get different children, so they
 *           do not see each other.
 *    6 - 9  number of this search, random, not 0
 *   10 - 13 number of the one it has chosen, 0 for nobody
 *   14      bits 0 - 1: which third of the genome, bit 2: ready
 *   15 - 30 a third of the genome
 *
 * "Ready" means: I have all of the genome of the one I chose, it chose me,
 * and I have waited long enough for somebody nearer. A badge that is ready
 * does not change its mind while it still hears the other one say the same.
 * Whoever hears "ready" from the one it is ready for has decided. It keeps on
 * sending for a while, so that the other one hears it as well.
 */
#include <string.h>
#include "mate.h"
#include "rng.h"

#define MAGIC    0xC7
#define VERSION_ 1          // raise it when a child of the same parents changes
#define THIRD    16
#define PARTS    (GENOME_SIZE / THIRD)
#define READY    4
#define PEERS    4
#define GONE_MS  2500       // not heard for that long: gone
#define LOYALTY  6          // dB another one has to be nearer to be preferred
#define MUTUAL   3          // dB in favour of one that has chosen this badge
/*
 * In a hall the first one that answers is hardly ever the one you hold your
 * badge against. So nobody is ready at once: next to each other it takes
 * under a second, and the weaker the signal, the longer.
 */
#define NEAR     (-52)      // dBm
#define WAIT_MS  800
#define WAIT_DB  250        // ms more for each dB below NEAR

typedef struct {
	uint32_t id, chose;
	uint32_t heard;         // when
	int16_t rssi;           // average, in 1/8 dBm
	uint8_t parts, ready;
	uint8_t genome[GENOME_SIZE];
} peer_t;

static genome_t own;
static uint32_t me;
static peer_t peers[PEERS];
static peer_t *chosen;
static uint32_t since;      // chosen since when
static uint8_t ready, decided, turn;

static uint32_t get32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
}

void mate_begin(const genome_t *g, uint32_t session)
{
	own = *g;
	me = session ? session : 1;
	memset(peers, 0, sizeof(peers));
	chosen = NULL;
	ready = decided = turn = 0;
}

int mate_ad(uint8_t ad[MATE_AD_LEN])
{
	ad[0] = MATE_AD_LEN - 1;
	ad[1] = 0xFF;
	ad[2] = ad[3] = 0xFF;
	ad[4] = MAGIC;
	ad[5] = VERSION_;
	put32(ad + 6, me);
	put32(ad + 10, chosen ? chosen->id : 0);
	ad[14] = turn | (ready ? READY : 0);
	memcpy(ad + 15, (const uint8_t *)&own + turn * THIRD, THIRD);
	turn = (turn + 1) % PARTS;
	return MATE_AD_LEN;
}

static peer_t *peer_for(uint32_t id, int rssi, uint32_t now)
{
	peer_t *free = NULL;
	for (int i = 0; i < PEERS; i++) {
		peer_t *p = &peers[i];
		if (p->id == id)
			return p;
		// An empty place, or that of the weakest one
		if (p == chosen)
			continue;
		if (!p->id) {
			if (!free || free->id)
				free = p;
		} else if (p->rssi < rssi * 8 && (!free || (free->id && p->rssi < free->rssi))) {
			free = p;
		}
	}
	if (free) {
		memset(free, 0, sizeof(*free));
		free->id = id;
		free->rssi = rssi * 8;
		free->heard = now;
	}
	return free;
}

static void choose(uint32_t now)
{
	int best = -32768;
	peer_t *pick = NULL;

	for (int i = 0; i < PEERS; i++) {
		peer_t *p = &peers[i];
		if (p->id && now - p->heard > GONE_MS) {
			if (p == chosen) {
				chosen = NULL;
				ready = 0;
			}
			p->id = 0;
		}
	}
	// The other one changed its mind before it was ready itself, so it
	// has not decided either
	if (ready && chosen->chose != me)
		ready = 0;
	if (ready)
		return;
	for (int i = 0; i < PEERS; i++) {
		peer_t *p = &peers[i];
		if (!p->id || (p->ready && p->chose != me))
			continue; // nobody, or taken
		int score = p->rssi;
		if (p == chosen)
			score += LOYALTY * 8;
		if (p->chose == me)
			score += MUTUAL * 8;
		if (score > best) {
			best = score;
			pick = p;
		}
	}
	if (pick != chosen)
		since = now;
	chosen = pick;
	if (!chosen)
		return;
	int below = NEAR - chosen->rssi / 8;
	ready = chosen->chose == me && chosen->parts == (1 << PARTS) - 1
		&& now - since >= WAIT_MS + (uint32_t)(below > 0 ? below * WAIT_DB : 0);
}

void mate_hear(const uint8_t *ad, int len, int rssi, uint32_t now)
{
	if (len != MATE_AD_LEN || ad[0] != MATE_AD_LEN - 1 || ad[1] != 0xFF
				|| ad[2] != 0xFF || ad[3] != 0xFF || ad[4] != MAGIC
				|| ad[5] != VERSION_)
		return;
	uint32_t id = get32(ad + 6);
	int part = ad[14] & 3;
	if (!id || id == me || part >= PARTS || rssi < MATE_RSSI_MIN || decided)
		return;
	peer_t *p = peer_for(id, rssi, now);
	if (!p)
		return;
	p->heard = now;
	p->rssi += (rssi * 8 - p->rssi) / 4;
	p->chose = get32(ad + 10);
	p->ready = !!(ad[14] & READY);
	if (!(p->parts >> part & 1)) {
		memcpy(p->genome + part * THIRD, ad + 15, THIRD);
		p->parts |= 1 << part;
	}
	choose(now);
}

int mate_decided(uint32_t now, genome_t *partner, uint32_t *seed)
{
	if (decided)
		return 0;
	choose(now);
	if (!ready || !chosen->ready || chosen->chose != me)
		return 0;
	decided = 1;
	memcpy(partner, chosen->genome, GENOME_SIZE);
	uint32_t both[2] = { me, chosen->id };
	if (both[0] > both[1]) {
		both[0] = chosen->id;
		both[1] = me;
	}
	*seed = hash32(both, sizeof(both), 0);
	return 1;
}

int mate_nearest(void)
{
	int best = 0;
	for (int i = 0; i < PEERS; i++)
		if (peers[i].id && (!best || peers[i].rssi / 8 > best))
			best = peers[i].rssi / 8;
	return best;
}
