// Host stand-in for the chip headers, for test/test_store.c
#ifndef STUB_COMMON_H
#define STUB_COMMON_H
#include <stdint.h>
#define USB_IRQn 0
static inline void PFIC_DisableIRQ(int n) { (void)n; }
static inline void PFIC_EnableIRQ(int n) { (void)n; }
#endif
