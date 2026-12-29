/*
 * Lean firmware for the 44 x 11 LED name badge (CH582M, USB-C, 2 keys).
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 *
 * The boards this firmware is built for. See docs/HARDWARE.md.
 *
 * Default: the USB-C badge with KEY2 next to the USB port.
 * BOARD_MICRO_USB (make BOARD=micro-usb): the first generation with Micro
 * USB. From the FOSSASIA source it differs in two places: LED pin T is PB23
 * instead of PB6 (src/scan.c), and KEY1 connects PA1 to VCC instead of GND.
 */
#ifndef __HW_H__
#define __HW_H__

#include "CH58x_common.h"

#define KEY1_PIN    GPIO_Pin_1   // PA1. Wakes the badge.
#ifdef BOARD_MICRO_USB
// high when pressed, internal pull-down
#define KEY1_PULL   GPIO_ModeIN_PD
#define KEY1_EDGE   GPIO_ITMode_RiseEdge
#define key1_down() (!!GPIOA_ReadPortPin(KEY1_PIN))
#else
// low when pressed, internal pull-up
#define KEY1_PULL   GPIO_ModeIN_PU
#define KEY1_EDGE   GPIO_ITMode_FallEdge
#define key1_down() (!GPIOA_ReadPortPin(KEY1_PIN))
#endif
#define KEY2_PIN    GPIO_Pin_22  // PB22, low when pressed. Boot pin of the chip.
#define CHARGE_PIN  GPIO_Pin_0   // PA0, low while the battery charges
#define BATT_PIN    GPIO_Pin_5   // PA5, ADC channel 1, battery through 182k/100k
#define BATT_ADC_CH 1

#define key2_down() (!GPIOB_ReadPortPin(KEY2_PIN))

#endif
