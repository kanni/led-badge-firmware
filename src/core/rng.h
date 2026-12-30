#ifndef __RNG_H__
#define __RNG_H__

#include <stdint.h>

// xorshift32. Everything random in src/core comes from here, so that two
// badges that start from the same numbers arrive at the same creature.
static inline uint32_t rng_next(uint32_t *s)
{
	uint32_t x = *s ? *s : 0x9E3779B9;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	return *s = x;
}

// 0 .. n - 1
static inline uint32_t rng_below(uint32_t *s, uint32_t n)
{
	return (rng_next(s) >> 8) % n;
}

// FNV-1a with a final mix
static inline uint32_t hash32(const void *data, uint32_t len, uint32_t seed)
{
	const uint8_t *p = data;
	uint32_t h = 2166136261u ^ seed;
	while (len--)
		h = (h ^ *p++) * 16777619u;
	h ^= h >> 15;
	h *= 0x85EBCA6Bu;
	return h ^ h >> 13;
}

#endif
