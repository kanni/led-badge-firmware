/*
 * Lean firmware for the 44 x 11 LED name badge (CH582M, USB-C, 2 keys).
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 *
 * The one board this firmware is built for. See docs/HARDWARE.md.
 */
#ifndef __HW_H__
#define __HW_H__

#include "CH58x_common.h"

#define KEY1_PIN    GPIO_Pin_1   // PA1, low when pressed. Wakes the badge.
#define KEY2_PIN    GPIO_Pin_22  // PB22, low when pressed. Boot pin of the chip.
#define CHARGE_PIN  GPIO_Pin_0   // PA0, low while the battery charges
#define BATT_PIN    GPIO_Pin_5   // PA5, ADC channel 1, battery through 182k/100k
#define BATT_ADC_CH 1

#define key1_down() (!GPIOA_ReadPortPin(KEY1_PIN))
#define key2_down() (!GPIOB_ReadPortPin(KEY2_PIN))

#endif
