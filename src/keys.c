/*
 * The two keys. Scanned 50 times a second from the TMR3 interrupt.
 *
 * Holding KEY2 for 3 seconds enters the flashing mode (the ISP bootloader of
 * the chip). This is decided here in the interrupt, on the raw pin, so that
 * it keeps working when the main loop does not.
 *
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include "hw.h"
#include "keys.h"
#include "power.h"

#define SCAN_HZ        50
#define LONG_TICKS     (SCAN_HZ / 2)   // 0.5 s
#define BOOT_TICKS     (SCAN_HZ * 3)   // 3 s

static volatile uint8_t pending;
static void (*on_event)(void);

void keys_init(void)
{
	GPIOA_ModeCfg(KEY1_PIN, GPIO_ModeIN_PU);
	GPIOB_ModeCfg(KEY2_PIN, GPIO_ModeIN_PU);

	TMR3_TimerInit(FREQ_SYS / SCAN_HZ);
	TMR3_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
	PFIC_EnableIRQ(TMR3_IRQn);
}

void keys_on_event(void (*cb)(void))
{
	on_event = cb;
}

uint8_t keys_take(void)
{
	PFIC_DisableIRQ(TMR3_IRQn);
	uint8_t p = pending;
	pending = 0;
	PFIC_EnableIRQ(TMR3_IRQn);
	return p;
}

__HIGH_CODE
static void scan(int k, int down)
{
	static uint8_t filt[2], state[2], armed[2];
	static uint16_t hold[2];
	uint8_t ev = 0;

	// RC filter and Schmitt trigger, as in the FOSSASIA firmware
	filt[k] -= filt[k] >> 2;
	filt[k] += down ? 0x3F : 0;
	if (filt[k] > 200)
		state[k] = 1;
	else if (filt[k] < 55)
		state[k] = 0;

	// A key that is down when the firmware starts, such as KEY1 that just
	// switched the badge on, does not count until it was let go
	if (!state[k])
		armed[k] = 1;
	else if (!armed[k])
		return;

	if (state[k]) {
		if (hold[k] < 0xFFFF)
			hold[k]++;
		if (hold[k] == LONG_TICKS)
			ev = k ? KEY2_LONG : KEY1_LONG;
	} else {
		if (hold[k] > 0 && hold[k] < LONG_TICKS)
			ev = k ? KEY2_SHORT : KEY1_SHORT;
		else if (hold[k] >= LONG_TICKS && k)
			ev = KEY2_RELEASED;
		hold[k] = 0;
	}

	if (ev) {
		pending |= ev;
		if (on_event)
			on_event();
	}
}

__INTERRUPT
__HIGH_CODE
void TMR3_IRQHandler(void)
{
	static uint16_t boot_hold;

	if (TMR3_GetITFlag(TMR0_3_IT_CYC_END)) {
		TMR3_ClearITFlag(TMR0_3_IT_CYC_END);

		boot_hold = key2_down() ? boot_hold + 1 : 0;
		if (boot_hold >= BOOT_TICKS)
			enter_bootloader(); // does not return

		scan(0, key1_down());
		scan(1, key2_down());
	}
}
