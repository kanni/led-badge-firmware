/*
 * Battery, charging, power off and the way into the ISP bootloader.
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 */
#include "hw.h"
#include "power.h"

#define KEEP_BOOT_TRIED 0xB7

static uint8_t boot_missed;
uint8_t reset_keep; // what the last run left in R8_GLOB_RESET_KEEP

void power_init(void)
{
	// Was the bootloader asked for just before this start? Then it should
	// have run and kept the badge in flashing mode while KEY2 was down.
	GPIOB_ModeCfg(KEY2_PIN, GPIO_ModeIN_PU);
	reset_keep = R8_GLOB_RESET_KEEP;
	R8_GLOB_RESET_KEEP = 0;
	if (reset_keep == KEEP_BOOT_TRIED) {
		DelayMs(2);
		boot_missed = key2_down();
	}

	Calibration_LSI(Level_128);
	GPIOA_ModeCfg(CHARGE_PIN, GPIO_ModeIN_PU);
	GPIOA_ModeCfg(BATT_PIN, GPIO_ModeIN_Floating);
	ADC_ExtSingleChSampInit(SampleFreq_3_2, ADC_PGA_0);
	ADC_DataCalib_Rough();
	ADC_ChannelCfg(BATT_ADC_CH);
}

int bootloader_missed(void)
{
	return boot_missed;
}

/*
 * Restarts the chip in a way that runs the ISP bootloader. The bootloader
 * stays in flashing mode while PB22 (KEY2) is low, which it is: this is
 * called while KEY2 is held.
 *
 * A plain software reset starts the firmware again without the bootloader.
 * This is the sequence of the vendor's HardFault_Handler, whose reset counts
 * as a power-on reset. The FOSSASIA firmware reached the same handler by
 * jumping to address 0 and crashing on the way.
 */
__HIGH_CODE
void enter_bootloader(void)
{
	uint32_t irq;
	SYS_DisableAllIrq(&irq);
	R8_GLOB_RESET_KEEP = KEEP_BOOT_TRIED;

	FLASH_ROM_SW_RESET();
	sys_safe_access_enable();
	R16_INT32K_TUNE = 0xFFFF;
	sys_safe_access_enable();
	R8_RST_WDOG_CTRL |= RB_SOFTWARE_RESET;
	sys_safe_access_disable();
	while (1);
}

// What the FOSSASIA firmware did. Only used if enter_bootloader() missed.
void enter_bootloader_legacy(void)
{
	asm volatile("j 0x00");
}

#define KEEP_WOKE_BY_IRQ 0xA1

/*
 * Everything up to the shutdown itself. No interrupt may come in between:
 * the wake-up registers only take a write for a few cycles after their
 * unlock sequence, and an interrupt at the wrong moment makes the write
 * miss, without any sign of it.
 */
void poweroff_prepare(void)
{
	uint32_t irq;
	SYS_DisableAllIrq(&irq);

	// Stop wasting energy
	GPIOA_ModeCfg(GPIO_Pin_All, GPIO_ModeIN_Floating);
	GPIOB_ModeCfg(GPIO_Pin_All, GPIO_ModeIN_Floating);

	// Wake up on KEY1 or when the charger is plugged in
	GPIOA_ModeCfg(KEY1_PIN, GPIO_ModeIN_PU);
	GPIOA_ITModeCfg(KEY1_PIN, GPIO_ITMode_FallEdge);
	GPIOA_ModeCfg(CHARGE_PIN, GPIO_ModeIN_PU);
	GPIOA_ITModeCfg(CHARGE_PIN, GPIO_ITMode_FallEdge);
	PWR_PeriphWakeUpCfg(ENABLE, RB_SLP_GPIO_WAKE, Long_Delay);
	PFIC_EnableIRQ(GPIO_A_IRQn);
}

void poweroff(void)
{
	poweroff_prepare();
	LowPower_Shutdown(0);
}

/*
 * Waking up from the shutdown is a reset. Should the chip ever come back
 * without one, this starts the firmware again instead of the default
 * handler, which loops forever.
 */
__INTERRUPT
__HIGH_CODE
void GPIOA_IRQHandler(void)
{
	R16_PA_INT_IF = R16_PA_INT_IF;
	R8_GLOB_RESET_KEEP = KEEP_WOKE_BY_IRQ;
	SYS_ResetExecute();
	while (1);
}

int batt_raw(void)
{
	int sum = 0;
	for (int i = 0; i < 20; i++)
		sum += ADC_ExcutSingleConver();
	return sum / 20;
}

int charging(void)
{
	return GPIOA_ReadPortPin(CHARGE_PIN) == 0;
}

/*
 * 12 bit ADC, 2.1 V full scale, battery behind a 182k/100k divider:
 * 3.3 V is raw 2282 (0 %), 4.2 V is raw 2905 (100 %).
 * Negative when no battery is connected.
 */
int batt_percent(void)
{
	int p = (batt_raw() - 2282) * 100 / (2905 - 2282);
	return p > 100 ? 100 : p;
}
