/*
 * Framebuffer and the interrupt that scans it out to the LEDs.
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include <string.h>
#include "hw.h"
#include "display.h"

volatile uint16_t fb[LED_COLS];
static volatile uint8_t brightness = BRIGHTNESS_LEVELS - 1;

#define SCAN_HZ      4000
#define SCAN_TICK_US (1000000 / SCAN_HZ)

static volatile uint32_t frame_period; // us, 0: stopped
static volatile uint32_t frame_acc;    // us since the last tick
static volatile uint32_t frame_ticks;
static void (*on_tick)(void);

void disp_init(void)
{
	led_init();
	TMR0_TimerInit(FREQ_SYS / SCAN_HZ);
	TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
	PFIC_EnableIRQ(TMR0_IRQn);
}

void disp_clear(void)
{
	memset((void *)fb, 0, sizeof(fb));
}

void disp_set_brightness(uint8_t level)
{
	brightness = level < BRIGHTNESS_LEVELS ? level : BRIGHTNESS_LEVELS - 1;
}

void disp_on_tick(void (*cb)(void))
{
	on_tick = cb;
}

void disp_frame_clock(uint32_t period_us, int restart)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	frame_period = period_us;
	if (restart) {
		frame_acc = 0;
		frame_ticks = 0;
	}
	PFIC_EnableIRQ(TMR0_IRQn);
}

uint32_t disp_take_ticks(void)
{
	PFIC_DisableIRQ(TMR0_IRQn);
	uint32_t n = frame_ticks;
	frame_ticks = 0;
	PFIC_EnableIRQ(TMR0_IRQn);
	return n;
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
	static int i;
	int state;

	if (TMR0_GetITFlag(TMR0_3_IT_CYC_END)) {
		i++;
		state = i & 3;

		if (state == 0) {
			if ((i >> 1) >= LED_COLS)
				i = 0;
			led_write2dcol(i >> 2, fb[i >> 1], fb[(i >> 1) + 1]);
		}
		else if (state > brightness)
			leds_releaseall();

		TMR0_ClearITFlag(TMR0_3_IT_CYC_END);

		if (frame_period) {
			frame_acc += SCAN_TICK_US;
			if (frame_acc >= frame_period) {
				frame_acc -= frame_period;
				frame_ticks++;
				if (on_tick)
					on_tick();
			}
		}
	}
}
