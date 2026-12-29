/*
 * Lean firmware for the 44 x 11 LED name badge (CH582M, USB-C, 2 keys).
 * Based on the FOSSASIA Badge Magic firmware, Apache-2.0. See LICENSE.md.
 *
 *   KEY1 short  next message          KEY2 short  Bluetooth on / off
 *   KEY1 long   brightness            KEY2 long   off (KEY1 switches on)
 *                                     KEY2 3 s    flashing mode
 */
#include <string.h>
#include "hw.h"
#include "CH58xBLE_LIB.h"

#include "app.h"
#include "clips.h"
#include "display.h"
#include "keys.h"
#include "legacy.h"
#include "player.h"
#include "power.h"
#include "scan.h"
#include "store.h"

#include "ble/setup.h"
#include "ble/profile.h"
#include "usb/usb.h"

#include "res/bluetooth.xbm"

#define MS(ms) ((ms) * 8 / 5) // to TMOS ticks of 625 us

#define EV_KEYS        (1 << 0)
#define EV_STEP        (1 << 1) // the frame clock ticked
#define EV_UI          (1 << 2) // next step of the charging and Bluetooth screens
#define EV_BT_TIMEOUT  (1 << 3)
#define EV_UPLOADED    (1 << 4)
#define EV_BOOT_LEGACY (1 << 5)
#define EV_CONSOLE     (1 << 6)

#define BT_TIMEOUT_MS  (120 * 1000) // Bluetooth goes off when nobody connects

enum { SCR_PLAY, SCR_CHARGE, SCR_BT, SCR_LIVE, SCR_BLANK, SCR_TEST, SCR_UPLOAD };

static tmosTaskID task = INVALID_TASK_ID;
static uint8_t screen;
static uint8_t bt_on;
static uint8_t off_pending;
static settings_t settings;
static uint32_t upload_start, upload_ms, upload_bytes;
static uint8_t ui_step;
static volatile uint8_t console_cmd, console_arg;
static uint8_t test_pattern;
static uint32_t late_steps; // steps left out because the main loop was late
static volatile uint32_t idle_cycles; // spent stopped, interrupts included

/* Screens */

// Runs in the display interrupt, at every step of the player
static void frame_tick(void)
{
	tmos_set_event(task, EV_STEP);
}

static void draw_step(frame_t *f)
{
	flash_lock();
	player_step(f);
	flash_unlock();
}

// Shows the first step and has the second one ready for its time
static void play_start(void)
{
	frame_t f;
	draw_step(&f);
	disp_show_px(f.px, f.levels);
	disp_start_clock(f.us);
	draw_step(&f);
	disp_queue_px(f.px, f.levels, f.us);
}

/*
 * n steps have passed. The picture that was ready is on the display since
 * the first of them, and the next one is due at the next step.
 * More than one means that the main loop was held up. The steps in between
 * are left out, so that the animation stays in time.
 */
static void play_steps(uint32_t n)
{
	frame_t f;
	if (n > 1) {
		late_steps += n - 1;
		while (--n)
			draw_step(&f);
		disp_show_px(f.px, f.levels);
	}
	draw_step(&f);
	disp_queue_px(f.px, f.levels, f.us);
}

static void show(uint8_t scr)
{
	screen = scr;
	ui_step = 0;
	disp_stop_clock();
	tmos_stop_task(task, EV_UI);
	tmos_clear_event(task, EV_STEP | EV_UI);
	disp_clear();

	if (scr == SCR_PLAY) {
		play_start();
	} else {
		disp_show();
		if (scr == SCR_CHARGE || scr == SCR_BT || scr == SCR_TEST)
			tmos_set_event(task, EV_UI);
	}
}

static void show_play(void)
{
	player_restart();
	show(SCR_PLAY);
}

// A battery that fills up to the charge it has, the last bar blinking
static void draw_charge(void)
{
	const int x = 15;
	const uint16_t full = 0x7F << 2; // rows 2 .. 8
	int bars = batt_percent() / 10;
	if (bars < 0)
		bars = 0;
	if (bars > 9)
		bars = 9;
	bars += ui_step & 1;

	for (int c = 0; c < 12; c++) {
		if (c == 0 || c == 11 || (c >= 1 && c <= bars))
			fb[x + c] = full;
		else
			fb[x + c] = (1 << 2) | (1 << 8);
	}
	fb[x + 12] = 0x07 << 4;
}

static void draw_bluetooth(void)
{
	const int x = 10, row_bytes = bluetooth_width / 8;
	const int frames = bluetooth_height / LED_ROWS;
	const uint8_t *bits = &bluetooth_bits[(ui_step % frames) * LED_ROWS * row_bytes];

	for (int c = 0; c < bluetooth_width; c++) {
		uint16_t v = 0;
		for (int r = 0; r < LED_ROWS; r++)
			if (bits[r * row_bytes + c / 8] & (1 << (c & 7)))
				v |= 1 << r;
		fb[x + c] = v;
	}
}

/*
 * Test pictures for the levels of brightness, chosen on the console.
 *   0  16 steps from left to right, all rows
 *   1  the same steps, middle row only
 *   2  middle row at level 15 everywhere; every other pair of columns has
 *      all its other LEDs on as well
 *   3  as 2 with the middle row at level 4
 *   4  as 2, the other LEDs going on and off every second
 *   5  as 3, the other LEDs going on and off every second
 *   6  levels 0 to 15 as blocks of 2 columns, top half; bottom half the
 *      same next to columns that are fully on
 *   7  the rows at the levels 1, 2, 3, 4, 5, 6, 8, 10, 12, 14, 15, top
 *      to bottom
 *   16 + N  everything at level N (console: uN)
 */
static void draw_test(void)
{
	const int mid = LED_ROWS / 2;
	int p = test_pattern;
	int load_on = p < 4 || p > 5 || !(ui_step & 1);

	memset(fbl, 0, sizeof(fbl));
	for (int c = 0; c < LED_COLS; c++) {
		int step = c * 16 / LED_COLS;
		for (int r = 0; r < LED_ROWS; r++) {
			int v = 0;
			switch (p) {
			case 0: v = step; break;
			case 1: v = r == mid ? step : 0; break;
			case 2: case 3: case 4: case 5:
				if (r == mid)
					v = (p & 1) ? 4 : 15;
				else if ((c / 2) & 1)
					v = load_on ? 15 : 0;
				break;
			case 6:
				if (c < 32) {
					if (r < 5)
						v = c / 2;
					else if (r > 5)
						v = (c & 1) ? 15 : c / 2;
				}
				break;
			case 7: {
				static const uint8_t rows[LED_ROWS] = {
					1, 2, 3, 4, 5, 6, 8, 10, 12, 14, 15
				};
				v = rows[r];
				break;
			}
			default: v = p - 16;
			}
			disp_set_px(c, r, v);
		}
	}
}

/* Bluetooth */

static void bt_start(void)
{
	bt_on = 1;
	ble_enable_advertise();
	tmos_start_task(task, EV_BT_TIMEOUT, MS(BT_TIMEOUT_MS));
	if (screen != SCR_LIVE)
		show(SCR_BT);
}

static void bt_stop(void)
{
	bt_on = 0;
	tmos_stop_task(task, EV_BT_TIMEOUT);
	ble_disable_advertise();
	ble_disconnect();
	if (screen == SCR_BT || screen == SCR_LIVE)
		show_play();
}

void app_ble_connected(void)
{
	tmos_stop_task(task, EV_BT_TIMEOUT);
}

void app_ble_disconnected(void)
{
	clips_abort(); // what was played before the upload plays on
	if (screen == SCR_LIVE || screen == SCR_UPLOAD)
		show_play();
	if (bt_on) {
		ble_enable_advertise();
		tmos_start_task(task, EV_BT_TIMEOUT, MS(BT_TIMEOUT_MS));
	}
}

static uint32_t le32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put_le32(uint8_t *p, uint32_t v)
{
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
}

static void set_source(uint8_t source)
{
	player_set_source(source);
	if (settings.source != source) {
		settings.source = source;
		flash_lock();
		settings_save(&settings);
		flash_unlock();
	}
}

// A bar that grows from left to right with the upload
static void draw_upload(void)
{
	uint32_t total, pos = clips_progress(&total);
	int cols = total ? pos * LED_COLS / total : 0;
	disp_clear();
	for (int c = 0; c < LED_COLS; c++)
		fb[c] = c <= cols ? 0x07 << 4 : 1 << 5;
	disp_show();
}

/*
 * The upload of animations on F057, see docs/PROTOCOL.md:
 *   10                        what can you do
 *   11 size crc               begin
 *   12 offset data ...        data, answered only if something is wrong
 *   13                        commit
 *   14                        abort
 */
static int upload_command(const uint8_t *val, uint16_t len, uint8_t *reply)
{
	static uint32_t drawn;
	uint8_t status = CLIPS_BAD_ARG;

	reply[0] = val[0];
	switch (val[0]) {
	case 0x10:
		reply[1] = 0;
		reply[2] = 1;      // protocol version
		reply[3] = LEVELS;
		reply[4] = APP_WRITE_MAX & 0xFF;
		reply[5] = APP_WRITE_MAX >> 8;
		put_le32(reply + 6, CLIPS_MAX_SIZE);
		memcpy(reply + 10, VERSION, 8);
		return 18;

	case 0x11:
		if (len == 9)
			status = clips_begin(le32(val + 1), le32(val + 5));
		if (status == CLIPS_OK) {
			upload_start = TMOS_GetSystemClock();
			drawn = 0;
			ble_request_fast_link();
			if (screen != SCR_BLANK) {
				show(SCR_UPLOAD);
				draw_upload();
			}
		}
		break;

	case 0x12: {
		uint32_t expected = 0;
		if (len > 5)
			status = clips_data(le32(val + 1), val + 5, len - 5, &expected);
		if (status == CLIPS_OK) {
			if (screen == SCR_UPLOAD && expected - drawn >= 2048) {
				drawn = expected;
				draw_upload();
			}
			return 0;
		}
		put_le32(reply + 2, expected);
		reply[1] = status;
		return 6;
	}

	case 0x13: {
		uint32_t total;
		clips_progress(&total);
		status = clips_commit();
		if (status == CLIPS_OK) {
			upload_bytes = total;
			upload_ms = (TMOS_GetSystemClock() - upload_start) * 5 / 8;
			set_source(SOURCE_CLIPS);
		}
		if (screen == SCR_UPLOAD)
			show_play();
		break;
	}

	case 0x14:
		clips_abort();
		if (screen == SCR_UPLOAD)
			show_play();
		status = CLIPS_OK;
		break;
	}
	reply[1] = status;
	return 2;
}

/*
 * Commands on F057. The live mode:
 *   02 00      enter: the display shows what the app sends
 *   02 01      leave
 *   03 + 88    one frame: 44 columns, 16 bit little endian, bit 0 on top
 *   04 c + 6n  n columns of a frame with 16 levels, from column c on, 6
 *              bytes each as in a container. The frame is shown when its
 *              last column has come.
 * They are answered with one byte: 00 done, FF refused. 04 is only
 * answered when it is refused.
 */
#define LIVE_NO_ANSWER 0x100

static int live_command(const uint8_t *val, uint16_t len)
{
	if (val[0] == 0x02 && len >= 2) {
		if (val[1] == 0x00) {
			if (screen == SCR_BLANK)
				return 0xFF;
			show(SCR_LIVE);
			ble_request_fast_link();
			return 0;
		}
		if (val[1] == 0x01) {
			if (screen == SCR_LIVE)
				show_play();
			return 0;
		}
	} else if (val[0] == 0x03 && screen == SCR_LIVE) {
		len--;
		if (len > sizeof(fb))
			len = sizeof(fb);
		memcpy(fb, val + 1, len);
		disp_show();
		return 0;
	} else if (val[0] == 0x04 && screen == SCR_LIVE && len >= 2 + 6) {
		int col = val[1], n = (len - 2) / 6;
		if (col + n > LED_COLS)
			return 0xFF;
		memcpy(fbl[col], val + 2, n * 6);
		if (col + n == LED_COLS)
			disp_show_levels();
		return LIVE_NO_ANSWER;
	}
	return 0xFF;
}

int app_command(const uint8_t *val, uint16_t len, uint8_t *reply)
{
	if (val[0] >= 0x10 && val[0] <= 0x14)
		return upload_command(val, len, reply);
	int r = live_command(val, len);
	reply[0] = r;
	return r == LIVE_NO_ANSWER ? 0 : 1;
}

/* Uploads */

// May run in the USB interrupt
static void upload_done(void)
{
	tmos_set_event(task, EV_UPLOADED);
}

static void usb_rx(uint8_t *buf, uint16_t len)
{
	legacy_rx(buf, len);
}

/* Console on the USB serial port, for development */

static void console_rx(uint8_t *buf, uint16_t len)
{
	if (len) {
		console_cmd = buf[0];
		uint8_t c = len > 1 ? buf[1] : '0'; // one hex digit
		console_arg = c >= 'a' ? c - 'a' + 10 : c - '0';
		tmos_set_event(task, EV_CONSOLE);
	}
}

static char *put_s(char *p, const char *s)
{
	while (*s)
		*p++ = *s++;
	return p;
}

static char *put_u(char *p, const char *name, uint32_t v)
{
	char d[10];
	int n = 0;
	p = put_s(p, name);
	do {
		d[n++] = '0' + v % 10;
		v /= 10;
	} while (v);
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

/*
 * With on, the display interrupt may interrupt every other one, so that
 * the lengths of its slices do not depend on what the others do.
 */
static void irq_priorities(int on)
{
	static const uint8_t others[] = {
		TMR3_IRQn, USB_IRQn, BLEB_IRQn, BLEL_IRQn, RTC_IRQn, GPIO_A_IRQn
	};
	for (int i = 0; i < sizeof(others); i++)
		PFIC_SetPriority(others[i], on ? 0x80 : 0x00);
	PFIC_SetPriority(TMR0_IRQn, 0x00);
}

static void console(uint8_t cmd)
{
	static char line[160];
	char *p = line;

	switch (cmd) {
	case 's':
		p = put_s(p, "lean " VERSION);
		p = put_u(p, " screen=", screen);
		p = put_u(p, " bt=", bt_on);
		p = put_u(p, " conn=", ble_connected());
		p = put_u(p, " msgs=", store_count());
		p = put_u(p, " clips=", clips_count());
		p = put_u(p, " src=", settings.source);
		p = put_u(p, " bright=", settings.brightness);
		p = put_u(p, " batt=", batt_raw());
		p = put_u(p, " chg=", charging());
		p = put_u(p, " rst=", R8_RESET_STATUS & RB_RESET_FLAG);
		p = put_u(p, " keep=", reset_keep);
		p = put_u(p, " bootmiss=", bootloader_missed());
		p = put_u(p, " ramfree=", stack_free());
		break;
	case 'r': {
		// Refresh rate and the longest wait for the display interrupt
		// since the last r. Call twice: the time between counts.
		static uint32_t last;
		uint32_t n, wait, now = TMOS_GetSystemClock();
		disp_stats(&n, &wait);
		p = put_u(p, "refreshes=", n);
		p = put_u(p, " in_ms=", (now - last) * 5 / 8);
		p = put_u(p, " max_wait_cycles=", wait);
		p = put_u(p, " late_steps=", late_steps);
		// Share of the time the main loop runs, and the display
		// interrupt, in tenths of a percent
		uint32_t ms = (now - last) * 5 / 8;
		if (ms) {
			p = put_u(p, " main_permille=", 1000 - (idle_cycles / 60) / ms);
			p = put_u(p, " irq_permille=", (disp_irq_cycles() / 60) / ms);
		}
		idle_cycles = 0;
		last = now;
		late_steps = 0;
		break;
	}
	case 'g': // test picture
		test_pattern = console_arg;
		show(SCR_TEST);
		p = put_u(p, "test picture ", test_pattern);
		break;
	case 'u': // everything at one level
		test_pattern = 16 + console_arg;
		show(SCR_TEST);
		p = put_u(p, "all at level ", console_arg);
		break;
	case 'l': // curve from level to time lit
		disp_set_curve(console_arg);
		if (screen == SCR_TEST)
			show(SCR_TEST);
		p = put_u(p, "curve ", console_arg);
		break;
	case 'c': // 1: discharge the LED lines between two pairs
		disp_discharge = console_arg;
		p = put_u(p, "discharge ", console_arg);
		break;
	case 'k': // 0: lone LEDs as bright as they get ... 8: fully held back
		disp_set_share(console_arg);
		if (screen == SCR_TEST)
			show(SCR_TEST);
		p = put_u(p, "share ", console_arg);
		break;
	case 'd': // 0: 20 mA drive above 5 LEDs, 1: always, 2: never
		disp_set_drive(console_arg);
		if (screen == SCR_TEST)
			show(SCR_TEST);
		p = put_u(p, "drive ", console_arg);
		break;
	case 'q': // 1: the display interrupt may interrupt the others
		irq_priorities(console_arg);
		p = put_u(p, "display first ", console_arg);
		break;
	case 'b': // Bluetooth on or off, as KEY2 does
		if (console_arg)
			bt_start();
		else
			bt_stop();
		p = put_u(p, "bluetooth ", bt_on);
		break;
	case 'x': // back to the messages
		show_play();
		p = put_s(p, "play");
		break;
	case 'f': // flash timing and the last upload
		p = put_u(p, "erase_us=", clips_erase_cycles / 60);
		p = put_u(p, " write_us=", clips_write_cycles / 60);
		p = put_u(p, " upload_bytes=", upload_bytes);
		p = put_u(p, " upload_ms=", upload_ms);
		break;
	case 'm': {
		// Is the data flash readable like memory? May crash if not.
		__attribute__((aligned(4))) uint8_t a[64];
		flash_lock();
		EEPROM_READ(0, a, sizeof(a));
		flash_unlock();
		p = put_u(p, "mapped=", !memcmp(a, (void *)0x70000, sizeof(a)));
		break;
	}
	case 'p': {
		// Sets up the wake-up as for power off, shows what the registers
		// took and how KEY1 comes through, then restarts
		poweroff_prepare();
		PFIC_DisableIRQ(GPIO_A_IRQn);
		PFIC_EnableIRQ(USB_IRQn);
		p = put_u(p, "wake_ctrl=", R8_SLP_WAKE_CTRL);
		p = put_u(p, " power_ctrl=", R8_SLP_POWER_CTRL);
		p = put_u(p, " int_en=", R16_PA_INT_EN);
		p = put_u(p, " int_mode=", R16_PA_INT_MODE);
		p = put_u(p, " pa_out=", R32_PA_OUT & 3);
		p = put_u(p, " pa_pu=", R32_PA_PU & 3);
		p = put_u(p, " pa_in=", R32_PA_PIN & 3);
		p = put_u(p, " int_if=", R16_PA_INT_IF);
		p = put_s(p, "\r\n");
		cdc_tx_poll((uint8_t *)line, p - line, 50);
		// 5 seconds to press KEY1
		for (int i = 0; i < 10; i++) {
			DelayMs(500);
			p = put_u(line, "pa_in=", R32_PA_PIN & 3);
			p = put_u(p, " int_if=", R16_PA_INT_IF);
			p = put_s(p, "\r\n");
			cdc_tx_poll((uint8_t *)line, p - line, 50);
		}
		SYS_ResetExecute();
		break;
	}
	default:
		p = put_s(p, "s r f gN uN lN kN cN dN qN bN x m p");
	}
	p = put_s(p, "\r\n");
	cdc_tx_poll((uint8_t *)line, p - line, 50);
}

/* Keys */

static void keys_wake(void)
{
	tmos_set_event(task, EV_KEYS);
}

static void handle_keys(uint8_t keys)
{
	if (keys & KEY2_RELEASED) {
		if (off_pending)
			poweroff();
	}
	if (off_pending)
		return;

	if (keys & KEY1_SHORT) {
		if (screen == SCR_CHARGE || screen == SCR_TEST) {
			show_play();
		} else if (screen == SCR_PLAY) {
			player_next();
			show(SCR_PLAY);
		}
	}
	if (keys & KEY1_LONG) {
		settings.brightness = (settings.brightness + 1) % BRIGHTNESS_LEVELS;
		disp_set_brightness(settings.brightness);
		disp_refresh();
		flash_lock();
		settings_save(&settings);
		flash_unlock();
	}
	if (keys & KEY2_SHORT) {
		if (bt_on)
			bt_stop();
		else
			bt_start();
	}
	if (keys & KEY2_LONG) {
		// Dark at once: let go now to switch off, keep holding for the
		// flashing mode
		off_pending = 1;
		if (bt_on)
			bt_stop();
		show(SCR_BLANK);
	}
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

	if (events & EV_STEP) {
		uint32_t n = disp_take_ticks();
		if (screen == SCR_PLAY && n)
			play_steps(n);
		return events ^ EV_STEP;
	}

	if (events & EV_UI) {
		if (screen == SCR_CHARGE) {
			// Charger gone or battery full: off again, as before it came
			static uint8_t not_charging;
			not_charging = charging() ? 0 : not_charging + 1;
			if (not_charging >= 4)
				poweroff();
			draw_charge();
		} else if (screen == SCR_BT) {
			draw_bluetooth();
		} else if (screen == SCR_TEST) {
			draw_test();
			disp_show_levels();
			tmos_start_task(task, EV_UI, MS(1000));
		}
		ui_step++;
		if (screen == SCR_CHARGE || screen == SCR_BT) {
			disp_show();
			tmos_start_task(task, EV_UI, MS(500));
		}
		return events ^ EV_UI;
	}

	if (events & EV_BT_TIMEOUT) {
		if (bt_on && !ble_connected())
			bt_stop();
		return events ^ EV_BT_TIMEOUT;
	}

	if (events & EV_UPLOADED) {
		// A legacy upload is complete
		set_source(SOURCE_MESSAGES);
		if (screen != SCR_LIVE && screen != SCR_BLANK)
			show_play();
		return events ^ EV_UPLOADED;
	}

	if (events & EV_BOOT_LEGACY) {
		static uint8_t hold;
		hold = key2_down() ? hold + 1 : 0;
		if (hold > 10)
			enter_bootloader_legacy();
		return events ^ EV_BOOT_LEGACY;
	}

	if (events & EV_CONSOLE) {
		console(console_cmd);
		return events ^ EV_CONSOLE;
	}

	return 0;
}

static void ble_setup(void)
{
	ble_hardwareInit();
	tmos_clockInit();

	peripheral_init();
	ble_disable_advertise(); // until KEY2 switches Bluetooth on

	devInfo_registerService();
	legacy_registerService();
	batt_registerService();
	ng_registerService();
}

int main()
{
	SetSysClock(CLK_SOURCE_PLL_60MHz);
	stack_fill();

	// First of all: from here on, holding KEY2 enters the flashing mode
	power_init();
	keys_init();

	legacy_on_done(upload_done);
	hiddev_onWrite(usb_rx);
	cdc_onWrite(console_rx);
	usb_start();

	settings_load(&settings);
	disp_set_brightness(settings.brightness);
	clips_load();
	player_set_source(settings.source);
	disp_init();
	store_load();

	ble_setup();
	irq_priorities(1);
	task = TMOS_ProcessEventRegister(app_task);
	keys_on_event(keys_wake);
	disp_on_tick(frame_tick);

	if (bootloader_missed())
		tmos_start_reload_task(task, EV_BOOT_LEGACY, MS(200));

	// Woken by the charger: show the battery until a key is pressed
	if (charging() && !key1_down())
		show(SCR_CHARGE);
	else
		show_play();

	PFIC->SCTLR &= ~(1 << 2); // wfi is a nap, not the deep sleep
	while (1) {
		// With Bluetooth on, the main loop spins as it always did.
		// Stopping the processor then as well is untested: when it was
		// tried, the computer used for the test had Bluetooth trouble of
		// its own, and the two could not be told apart.
		if (bt_on) {
			TMOS_SystemProcess();
			continue;
		}

		// Without it, the processor stops until the next interrupt. The
		// display interrupt alone wakes it 5500 times a second and more;
		// looking for work every 8th time is plenty: 1.5 ms.
		static uint8_t skip;
		if (!(++skip & 7))
			TMOS_SystemProcess();
		uint32_t t = R32_TMR1_COUNT;
		__WFI();
		__nop();
		idle_cycles += (R32_TMR1_COUNT - t) & 0x03FFFFFF;
	}
}
