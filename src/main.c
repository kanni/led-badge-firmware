/*
 * Badge Pets: a creature of its own on every 44 x 11 LED name badge
 * (CH582M, 2 keys), and children of two badges that meet.
 * Hardware code based on the FOSSASIA Badge Magic firmware, Apache-2.0.
 * See LICENSE.md.
 *
 *   KEY1 short  next view             KEY2 short  look for a mate, on / off
 *   KEY1 long   brightness            KEY2 long   off (KEY1 switches on)
 *                                     KEY2 3 s    flashing mode
 *
 * What there is to see and all rules of life are in src/core, which knows
 * nothing about the badge.
 */
#include <string.h>
#include "hw.h"
#include "ISP583.h"
#include "CH58xBLE_LIB.h"

#include "display.h"
#include "keys.h"
#include "power.h"
#include "saved.h"
#include "ble/radio.h"
#include "core/mate.h"
#include "core/rng.h"
#include "core/scene.h"
#include "core/world.h"
#include "usb/usb.h"

#define MS(ms) ((ms) * 8 / 5) // to TMOS ticks of 625 us

#define EV_KEYS     (1 << 0)
#define EV_FRAME    (1 << 1) // the frame clock ticked
#define EV_CONSOLE  (1 << 2)
#define EV_CHARGE   (1 << 3) // next step of the charging screen
#define EV_TIMEOUT  (1 << 4) // nobody came
#define EV_SILENT   (1 << 5) // the other badge has had time to notice

#define SEARCH_MS   (60 * 1000)

static tmosTaskID task = INVALID_TASK_ID;
static uint8_t charge_screen, off_pending, searching, brightness;
static uint32_t noise;      // everything random starts here
static uint32_t late;       // frames that came too late
static char line[64];       // from the console
static volatile uint8_t line_len;

/*
 * The moment of a key press, on a 60 MHz clock, is as random as it gets
 * here. The unique number of the chip keeps two badges apart that were
 * switched on together.
 */
static void stir_noise(void)
{
	uint32_t x[2] = { R32_TMR1_COUNT, TMOS_GetSystemClock() };
	noise = hash32(x, sizeof(x), noise);
}

/* Display */

// In the memory the world works in, which is free once a frame is computed
_Static_assert(sizeof(canvas_t) <= sizeof(world_scratch), "no room to draw");
#define canvas (*(canvas_t *)world_scratch)

static void to_display(void)
{
	for (int x = 0; x < COLS; x++)
		for (int y = 0; y < ROWS; y++)
			disp_set_px(x, y, canvas[y][x]);
}

static void frame_tick(void) // in the display interrupt
{
	tmos_set_event(task, EV_FRAME);
}

static void next_frame(void)
{
	scene_frame(canvas);
	to_display();
	disp_queue_px(fbl, 1, FRAME_MS * 1000);

	const genome_t *child = scene_newborn();
	if (child)
		saved_add(child, scene_met());
}

static void play(void)
{
	charge_screen = 0;
	tmos_stop_task(task, EV_CHARGE);
	disp_stop_clock();
	scene_frame(canvas);
	to_display();
	disp_show_levels();
	disp_start_clock(FRAME_MS * 1000);
	next_frame();
}

static void dark(void)
{
	disp_stop_clock();
	disp_clear();
	disp_show();
}

// A battery that fills up to the charge it has, the last bar blinking
static void draw_charge(void)
{
	static uint8_t step;
	const int x = 15;
	const uint16_t full = 0x7F << 2; // rows 2 .. 8
	int bars = batt_percent() / 10;
	bars = bars < 0 ? 0 : bars > 9 ? 9 : bars;
	bars += step++ & 1;

	disp_clear();
	for (int c = 0; c < 12; c++)
		fb[x + c] = c == 0 || c == 11 || c <= bars ? full : 1 << 2 | 1 << 8;
	fb[x + 12] = 0x07 << 4;
	disp_show();
}

/* Meeting others */

static uint32_t now_ms(void)
{
	return TMOS_GetSystemClock() / 8 * 5;
}

static void heard(const uint8_t *data, int len, int rssi)
{
	genome_t partner;
	uint32_t seed;

	if (!searching)
		return;
	mate_hear(data, len, rssi, now_ms());
	if (mate_decided(now_ms(), &partner, &seed)) {
		searching = 0;
		tmos_stop_task(task, EV_TIMEOUT);
		// The radio goes on for a while: the other one may not know yet
		tmos_start_task(task, EV_SILENT, MS(MATE_LINGER_MS));
		scene_meet(&partner, seed);
	}
}

static void search(int on)
{
	if (on) {
		stir_noise();
		mate_begin(scene_genome(), noise);
		searching = 1;
		tmos_stop_task(task, EV_SILENT);
		if (!radio_is_on())
			radio_start(mate_ad, heard);
		tmos_start_task(task, EV_TIMEOUT, MS(SEARCH_MS));
	} else {
		searching = 0;
		tmos_stop_task(task, EV_TIMEOUT);
		radio_stop();
	}
	scene_search(on);
}

/* Console on the USB serial port. A command is a line. */

static void console_rx(uint8_t *buf, uint16_t len) // in the USB interrupt
{
	static uint8_t n;
	while (len--) {
		uint8_t c = *buf++;
		if (line_len)
			return; // the last one is still being worked on
		if (c == '\r' || c == '\n') {
			if (n) {
				line[n] = 0;
				line_len = n;
				n = 0;
				tmos_set_event(task, EV_CONSOLE);
			}
		} else if (n < sizeof(line) - 1) {
			line[n++] = c;
		}
	}
}

static char *put_s(char *p, const char *s)
{
	while (*s)
		*p++ = *s++;
	return p;
}

static char *put_n(char *p, const char *name, int32_t v)
{
	char d[10];
	int n = 0;
	p = put_s(p, name);
	uint32_t u = v < 0 ? -(uint32_t)v : (uint32_t)v;
	if (v < 0)
		*p++ = '-';
	do {
		d[n++] = '0' + u % 10;
		u /= 10;
	} while (u);
	while (n)
		*p++ = d[--n];
	return p;
}

extern char _ebss[], _eusrstack[];
#define STACK_FILL 0xA5

static void stack_fill(void)
{
	char here;
	for (char *p = _ebss; p < &here - 64; p++)
		*p = STACK_FILL;
}

static uint32_t stack_free(void)
{
	char *p = _ebss;
	while (p < _eusrstack && *p == STACK_FILL)
		p++;
	return p - _ebss;
}

static void console(void)
{
	static char out[200];
	char *p = out;
	genome_t g;

	switch (line[0]) {
	case 's': {
		uint32_t n, wait;
		char name[NAME_MAX];
		genome_name(scene_genome(), name);
		disp_stats(&n, &wait);
		p = put_s(p, "pets " VERSION " ");
		p = put_s(p, name);
		p = put_n(p, " gen=", scene_genome()->gen);
		p = put_n(p, " met=", scene_met());
		p = put_n(p, " view=", scene_view_now());
		p = put_n(p, " busy=", scene_busy());
		p = put_n(p, " radio=", radio_is_on());
		p = put_n(p, " heard=", radio_heard);
		p = put_n(p, " errors=", radio_errors);
		p = put_n(p, " nearest=", mate_nearest());
		p = put_n(p, " late=", late);
		p = put_n(p, " batt=", batt_raw());
		p = put_n(p, " ramfree=", stack_free());
		break;
	}
	case 'g': { // the genome
		const uint8_t *b = (const uint8_t *)scene_genome();
		for (int i = 0; i < GENOME_SIZE; i++) {
			*p++ = "0123456789abcdef"[b[i] >> 4];
			*p++ = "0123456789abcdef"[b[i] & 15];
		}
		break;
	}
	case 'n': // a new wild one, from the text that follows or by chance
		if (searching || scene_busy()) {
			p = put_s(p, "busy");
			break;
		}
		stir_noise();
		scene_wild(line_len > 2 ? hash32(line + 2, line_len - 2, 0) : noise);
		p = put_s(p, "a new one is hatching");
		break;
	case 'u': // back to the one before
		if (searching || scene_busy()) {
			p = put_s(p, "busy");
		} else if (saved_before(1, &g)) {
			saved_add(&g, scene_met());
			scene_start(&g, noise);
			p = put_s(p, "the one before is back");
		} else {
			p = put_s(p, "there is none");
		}
		break;
	case 'm':
		if (!scene_busy() && !charge_screen)
			search(!searching);
		p = put_n(p, "looking=", searching);
		break;
	case 'v':
		scene_view(scene_view_now() + 1);
		p = put_n(p, "view=", scene_view_now());
		break;
	default:
		p = put_s(p, "s status, g genome, n [text] new, u undo, m mate, v view");
	}
	p = put_s(p, "\r\n");
	line_len = 0;
	cdc_tx_poll((uint8_t *)out, p - out, 50);
}

/* Keys */

static void keys_wake(void)
{
	tmos_set_event(task, EV_KEYS);
}

static void handle_keys(uint8_t keys)
{
	stir_noise();
	if ((keys & KEY2_RELEASED) && off_pending)
		poweroff();
	if (off_pending)
		return;

	if (keys & KEY2_LONG) {
		// Dark at once: let go now to switch off, keep holding for the
		// flashing mode
		off_pending = 1;
		search(0);
		tmos_stop_task(task, EV_CHARGE);
		dark();
		return;
	}
	if (charge_screen) {
		if (keys & (KEY1_SHORT | KEY2_SHORT))
			play();
		return;
	}
	if ((keys & KEY1_SHORT) && !searching)
		scene_view(scene_view_now() + 1);
	if (keys & KEY1_LONG) {
		brightness = (brightness + 1) % BRIGHTNESS_LEVELS;
		disp_set_brightness(brightness);
		saved_set_brightness(brightness);
	}
	if ((keys & KEY2_SHORT) && !scene_busy())
		search(!searching);
}

static uint16_t app_task(tmosTaskID id, uint16_t events)
{
	if (events & SYS_EVENT_MSG) {
		uint8_t *msg = tmos_msg_receive(task);
		if (msg)
			tmos_msg_deallocate(msg);
		return events ^ SYS_EVENT_MSG;
	}
	if (events & EV_KEYS) {
		handle_keys(keys_take());
		return events ^ EV_KEYS;
	}
	if (events & EV_FRAME) {
		uint32_t n = disp_take_ticks();
		if (n > 1)
			late += n - 1;
		if (n && !charge_screen && !off_pending)
			next_frame();
		return events ^ EV_FRAME;
	}
	if (events & EV_TIMEOUT) {
		search(0);
		return events ^ EV_TIMEOUT;
	}
	if (events & EV_SILENT) {
		if (!searching)
			radio_stop();
		return events ^ EV_SILENT;
	}
	if (events & EV_CHARGE) {
		// Charger gone or battery full: off again, as before it came
		static uint8_t not_charging;
		not_charging = charging() ? 0 : not_charging + 1;
		if (not_charging >= 4)
			poweroff();
		draw_charge();
		tmos_start_task(task, EV_CHARGE, MS(500));
		return events ^ EV_CHARGE;
	}
	if (events & EV_CONSOLE) {
		if (line_len)
			console();
		return events ^ EV_CONSOLE;
	}
	return 0;
}

/*
 * The display interrupt may interrupt every other one, so that the lengths
 * of its slices do not depend on what the others do.
 */
static void irq_priorities(void)
{
	static const uint8_t others[] = {
		TMR3_IRQn, USB_IRQn, BLEB_IRQn, BLEL_IRQn, RTC_IRQn, GPIO_A_IRQn
	};
	for (int i = 0; i < sizeof(others); i++)
		PFIC_SetPriority(others[i], 0x80);
	PFIC_SetPriority(TMR0_IRQn, 0x00);
}

int main()
{
	genome_t g;
	__attribute__((aligned(4))) uint8_t uid[8];

	SetSysClock(CLK_SOURCE_PLL_60MHz);
	stack_fill();

	// First of all: from here on, holding KEY2 enters the flashing mode
	power_init();
	keys_init();

	cdc_onWrite(console_rx);
	usb_start();

	brightness = saved_brightness();
	disp_set_brightness(brightness);
	disp_init();
	radio_init();
	irq_priorities();
	task = TMOS_ProcessEventRegister(app_task);
	keys_on_event(keys_wake);
	disp_on_tick(frame_tick);

	GET_UNIQUE_ID(uid);
	noise = hash32(uid, sizeof(uid), batt_raw());
	uint16_t met = 0;
	if (saved_load(&g, &met)) {
		scene_set_met(met);
		scene_start(&g, noise);
	} else {
		// The very first start: the creature of this very chip hatches
		uint32_t chip = hash32(uid, sizeof(uid), 0);
		genome_wild(&g, chip);
		scene_start(&g, noise);
		scene_wild(chip);
	}

	// Woken by the charger: show the battery until a key is pressed
	if (charging() && !key1_down()) {
		charge_screen = 1;
		tmos_set_event(task, EV_CHARGE);
	} else {
		play();
	}

	PFIC->SCTLR &= ~(1 << 2); // wfi is a nap, not the deep sleep
	while (1) {
		// With Bluetooth on, the main loop spins, as in the firmware
		// this comes from: stopping the processor then is untested.
		if (radio_is_on()) {
			TMOS_SystemProcess();
			continue;
		}
		// Without it, the processor stops until the next interrupt. The
		// display interrupt alone wakes it 5500 times a second; looking
		// for work every 8th time is plenty.
		static uint8_t skip;
		if (!(++skip & 7))
			TMOS_SystemProcess();
		__WFI();
		__nop();
	}
}
