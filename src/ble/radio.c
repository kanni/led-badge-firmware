/*
 * Bluetooth advertisements, sent and received at the same time. There are no
 * connections. The roles are set up as in WCH's example CentPeri, which
 * advertises and scans at once.
 */
#include "CH58xBLE_LIB.h"
#include "setup.h"
#include "radio.h"
#include "../core/mate.h"

#define EV_AD    (1 << 0)
#define AD_TICKS 160            // 100 ms in units of 625 us, the shortest
                                // interval for one that takes no connections
/*
 * The library remembers every device it hears in one scan, and once it has
 * MAX_DEVICES of them it does not report any new ones until the next scan.
 * In a crowd that is soon. Hence short scans, and devices that are too
 * weak left out: the library does that before it counts them.
 */
#define SCAN_TICKS  1600        // 1 s
#define MAX_DEVICES 20

static uint8_t task = INVALID_TASK_ID;
static uint8_t central_up, scanning, on;
static int (*make_ad)(uint8_t *);
static void (*on_hear)(const uint8_t *, int, int);
uint32_t radio_heard, radio_errors;

static void check(bStatus_t s)
{
	if (s != SUCCESS)
		radio_errors++;
}

static void scan(void)
{
	if (!on || !central_up || scanning)
		return;
	bStatus_t s = GAPRole_CentralStartDiscovery(DEVDISC_MODE_ALL, FALSE, FALSE);
	check(s);
	scanning = s == SUCCESS;
}

static void central_event(gapRoleEvent_t *e)
{
	switch (e->gap.opcode) {
	case GAP_DEVICE_INIT_DONE_EVENT:
		central_up = 1;
		scan();
		break;
	case GAP_DEVICE_INFO_EVENT:
		radio_heard++;
		if (on && on_hear && e->deviceInfo.pEvtData)
			on_hear(e->deviceInfo.pEvtData, e->deviceInfo.dataLen,
						e->deviceInfo.rssi);
		break;
	case GAP_DEVICE_DISCOVERY_EVENT:
		scanning = 0;
		scan();
		break;
	}
}

static void state_changed(gapRole_States_t state, gapRoleEvent_t *e) {}

static gapRolesCBs_t peripheral_cbs = { state_changed, NULL, NULL };
static gapCentralRoleCB_t central_cbs = { NULL, central_event, NULL };
static gapBondCBs_t bond_cbs = { NULL, NULL };

static uint16_t radio_task(uint8_t id, uint16_t events)
{
	if (events & SYS_EVENT_MSG) {
		uint8_t *msg = tmos_msg_receive(task);
		if (msg)
			tmos_msg_deallocate(msg);
		return events ^ SYS_EVENT_MSG;
	}
	if (events & EV_AD) {
		uint8_t ad[31];
		if (on) {
			int len = make_ad(ad);
			check(GAPRole_SetParameter(GAPROLE_ADVERT_DATA, len, ad));
			// In case a scan could not be started the last time
			scan();
			tmos_start_task(task, EV_AD, AD_TICKS);
		}
		return events ^ EV_AD;
	}
	return 0;
}

static void advertise(uint8_t enable)
{
	check(GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(enable), &enable));
}

void radio_init(void)
{
	uint8_t off = FALSE, type = GAP_ADTYPE_ADV_NONCONN_IND, max = MAX_DEVICES;

	ble_hardwareInit();
	tmos_clockInit();
	GAPRole_PeripheralInit();
	GAPRole_CentralInit();
	task = TMOS_ProcessEventRegister(radio_task);

	GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(off), &off);
	GAPRole_SetParameter(GAPROLE_ADV_EVENT_TYPE, sizeof(type), &type);
	GAPRole_SetParameter(GAPROLE_MAX_SCAN_RES, sizeof(max), &max);
	GAP_SetParamValue(TGAP_DISC_ADV_INT_MIN, AD_TICKS);
	GAP_SetParamValue(TGAP_DISC_ADV_INT_MAX, AD_TICKS);
	GAP_SetParamValue(TGAP_DISC_SCAN, SCAN_TICKS);
	GAP_SetParamValue(TGAP_FILTER_ADV_REPORTS, FALSE);
	GAP_SetParamValue(TGAP_SCAN_RSSI_MIN, (uint8_t)MATE_RSSI_MIN);

	GGS_AddService(GATT_ALL_SERVICES);
	GATTServApp_AddService(GATT_ALL_SERVICES);

	GAPRole_PeripheralStartDevice(task, &bond_cbs, &peripheral_cbs);
	GAPRole_CentralStartDevice(task, &bond_cbs, &central_cbs);
}

void radio_start(int (*ad)(uint8_t *),
			void (*hear)(const uint8_t *, int, int))
{
	uint8_t buf[31];

	make_ad = ad;
	on_hear = hear;
	on = 1;
	int len = make_ad(buf);
	check(GAPRole_SetParameter(GAPROLE_ADVERT_DATA, len, buf));
	advertise(TRUE);
	scan();
	tmos_start_task(task, EV_AD, AD_TICKS);
}

void radio_stop(void)
{
	if (!on)
		return;
	on = 0;
	tmos_stop_task(task, EV_AD);
	advertise(FALSE);
	if (scanning)
		GAPRole_CentralCancelDiscovery();
}

int radio_is_on(void)
{
	return on;
}
