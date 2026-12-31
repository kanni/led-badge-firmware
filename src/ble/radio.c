/*
 * Bluetooth. For mating: advertisements, sent and received at the same time,
 * without a connection. For a phone: advertisements it can connect to, see
 * link.c. Never both at once. The roles are set up as in WCH's example CentPeri, which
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
static uint8_t central_up, scanning;
static uint8_t on;   // what is wanted: RADIO_...
static uint8_t sends; // what the advertisements were set up for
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
	if (on != RADIO_MATE || !central_up || scanning)
		return;
	bStatus_t s = GAPRole_CentralStartDiscovery(DEVDISC_MODE_ALL, FALSE, FALSE);
	check(s);
	scanning = s == SUCCESS;
}

static uint16_t handle = GAP_CONNHANDLE_INIT; // of the phone

static void central_event(gapRoleEvent_t *e)
{
	switch (e->gap.opcode) {
	case GAP_DEVICE_INIT_DONE_EVENT:
		central_up = 1;
		scan();
		break;
	case GAP_DEVICE_INFO_EVENT:
		radio_heard++;
		if (on == RADIO_MATE && on_hear && e->deviceInfo.pEvtData)
			on_hear(e->deviceInfo.pEvtData, e->deviceInfo.dataLen,
						e->deviceInfo.rssi);
		break;
	case GAP_DEVICE_DISCOVERY_EVENT:
		scanning = 0;
		scan();
		break;
	}
}

static void state_changed(gapRole_States_t state, gapRoleEvent_t *e)
{
	if (e->gap.opcode == GAP_LINK_ESTABLISHED_EVENT && e->gap.hdr.status == SUCCESS)
		handle = e->linkCmpl.connectionHandle;
	else if (e->gap.opcode == GAP_LINK_TERMINATED_EVENT)
		handle = GAP_CONNHANDLE_INIT;
}

static gapRolesCBs_t peripheral_cbs = { state_changed, NULL, NULL };
static gapCentralRoleCB_t central_cbs = { NULL, central_event, NULL };
static gapBondCBs_t bond_cbs = { NULL, NULL };

static void advertise(uint8_t enable)
{
	check(GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(enable), &enable));
}

/*
 * Brings what is sent in line with what is wanted. Advertisements stop, and
 * connections end, some time after they were told to, and the kind of
 * advertisement can only change in between. So this is called again every
 * 100 ms, until there is nothing left to do.
 */
static void adjust(void)
{
	uint8_t state = GAPROLE_INIT;
	GAPRole_GetParameter(GAPROLE_STATE, &state);
	state &= GAPROLE_STATE_ADV_MASK;

	if (handle != GAP_CONNHANDLE_INIT) {
		if (on != RADIO_PHONE)
			GAPRole_TerminateLink(handle);
		return;
	}
	if (state == GAPROLE_ADVERTISING) {
		if (sends != on)
			advertise(FALSE);
		return;
	}
	sends = on;
	if (on == RADIO_OFF)
		return;
	uint8_t type = on == RADIO_PHONE ? GAP_ADTYPE_ADV_IND : GAP_ADTYPE_ADV_NONCONN_IND;
	uint8_t ad[31];
	int len = make_ad(ad);
	GAPRole_SetParameter(GAPROLE_ADV_EVENT_TYPE, sizeof(type), &type);
	check(GAPRole_SetParameter(GAPROLE_ADVERT_DATA, len, ad));
	advertise(FALSE); // it only starts when this changes
	advertise(TRUE);
}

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
		adjust();
		if (on == RADIO_MATE && sends == on) {
			int len = make_ad(ad);
			check(GAPRole_SetParameter(GAPROLE_ADVERT_DATA, len, ad));
		}
		// In case a scan could not be started the last time
		scan();
		if (on || sends || handle != GAP_CONNHANDLE_INIT)
			tmos_start_task(task, EV_AD, AD_TICKS);
		return events ^ EV_AD;
	}
	return 0;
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

static void begin(int what, int (*ad)(uint8_t *))
{
	make_ad = ad;
	on = what;
	adjust();
	tmos_start_task(task, EV_AD, AD_TICKS);
}

void radio_start(int (*ad)(uint8_t *),
			void (*hear)(const uint8_t *, int, int))
{
	on_hear = hear;
	begin(RADIO_MATE, ad);
	scan();
}

static void quiet(void)
{
	if (scanning)
		GAPRole_CentralCancelDiscovery();
}

void radio_phone(int (*ad)(uint8_t *), uint8_t *name_ad, int len)
{
	quiet();
	check(GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA, len, name_ad));
	begin(RADIO_PHONE, ad);
}

void radio_stop(void)
{
	if (!on)
		return;
	begin(RADIO_OFF, make_ad);
	quiet();
}

// Also while the last things are being switched off
int radio_is_on(void)
{
	return on;
}

int radio_settling(void)
{
	return !on && (sends || scanning || handle != GAP_CONNHANDLE_INIT);
}

int radio_link(uint16_t *h)
{
	*h = handle;
	return handle != GAP_CONNHANDLE_INIT;
}
