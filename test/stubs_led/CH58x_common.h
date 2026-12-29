// Host stand-in for the chip headers, for test/ref/leddrv.c: the two GPIO
// ports are arrays that the test can look at.
#ifndef STUB_LED_COMMON_H
#define STUB_LED_COMMON_H
#include <stdint.h>
extern uint8_t fake_pa[0x20], fake_pb[0x20];
#define BA_PA fake_pa
#define BA_PB fake_pb
#define GPIO_DIR    0x00
#define GPIO_OUT    0x08
#define GPIO_PD_DRV 0x14
#define GPIO_Pin_0  (1u << 0)
#define GPIO_Pin_1  (1u << 1)
#define GPIO_Pin_2  (1u << 2)
#define GPIO_Pin_3  (1u << 3)
#define GPIO_Pin_4  (1u << 4)
#define GPIO_Pin_5  (1u << 5)
#define GPIO_Pin_6  (1u << 6)
#define GPIO_Pin_7  (1u << 7)
#define GPIO_Pin_8  (1u << 8)
#define GPIO_Pin_9  (1u << 9)
#define GPIO_Pin_10 (1u << 10)
#define GPIO_Pin_11 (1u << 11)
#define GPIO_Pin_12 (1u << 12)
#define GPIO_Pin_13 (1u << 13)
#define GPIO_Pin_14 (1u << 14)
#define GPIO_Pin_15 (1u << 15)
#define GPIO_Pin_16 (1u << 16)
#define GPIO_Pin_17 (1u << 17)
#define GPIO_Pin_18 (1u << 18)
#define GPIO_Pin_19 (1u << 19)
#define GPIO_Pin_20 (1u << 20)
#define GPIO_Pin_21 (1u << 21)
#define GPIO_Pin_22 (1u << 22)
#define GPIO_Pin_23 (1u << 23)
#endif
