#ifndef __MATE_H__
#define __MATE_H__

#include "genome.h"

/*
 * How two badges find each other and agree to mate, without a connection.
 *
 * A badge that is looking sends advertisements that anybody can receive.
 * Each carries a third of its genome, a random number that stands for this
 * search, and the number of the badge it has chosen. It chooses the one that
 * is nearest by signal strength. Two that chose each other and have all of
 * each other's genome mate.
 *
 * Nothing in here touches the hardware; the time comes in as milliseconds.
 */
#define MATE_AD_LEN   31
#define MATE_RSSI_MIN (-75)        // dBm. Weaker ones are too far away.
#define MATE_LINGER_MS 6000        // goes on sending for that long after it
                                   // has decided, for the other one to notice

void mate_begin(const genome_t *own, uint32_t session); // session: random
int mate_ad(uint8_t ad[MATE_AD_LEN]);  // the next advertisement to send
void mate_hear(const uint8_t *ad, int len, int rssi, uint32_t now);
// 1 once, when it is decided. Both badges get the same seed.
int mate_decided(uint32_t now, genome_t *partner, uint32_t *seed);

// For the console: signal of the nearest one, 0 if there is none
int mate_nearest(void);

#endif
