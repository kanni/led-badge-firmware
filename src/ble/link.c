#include <string.h>
#include "CH58xBLE_LIB.h"
#include "link.h"
#include "radio.h"

#define EV_SEND (1 << 0)
#define CHUNK   20 // what fits a notification without asking for more
#define TRIES   100

// 6E40000x-B5A3-F393-E0A9-E50E24DCCA9E, the last byte first
#define UUID(x) { 0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, \
		0x93, 0xF3, 0xA3, 0xB5, (x), 0x00, 0x40, 0x6E }
static const uint8_t service_uuid[ATT_UUID_SIZE] = UUID(1);
static const uint8_t rx_uuid[ATT_UUID_SIZE] = UUID(2);
static const uint8_t tx_uuid[ATT_UUID_SIZE] = UUID(3);

static const gattAttrType_t service = { ATT_UUID_SIZE, service_uuid };
static uint8_t rx_props = GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP;
static uint8_t tx_props = GATT_PROP_NOTIFY;
static uint8_t none;
static gattCharCfg_t cccd[1];

#define ATTR(uuid, size, permissions, value) \
	{ { (size), (const uint8_t *)(uuid) }, (permissions), 0, (uint8_t *)(value) }
static gattAttribute_t attrs[] = {
	ATTR(primaryServiceUUID, 2, GATT_PERMIT_READ, &service),
	ATTR(characterUUID, 2, GATT_PERMIT_READ, &rx_props),
	ATTR(rx_uuid, ATT_UUID_SIZE, GATT_PERMIT_WRITE, &none),
	ATTR(characterUUID, 2, GATT_PERMIT_READ, &tx_props),
	ATTR(tx_uuid, ATT_UUID_SIZE, 0, &none),
	ATTR(clientCharCfgUUID, 2, GATT_PERMIT_READ | GATT_PERMIT_WRITE, cccd),
};
#define TX_ATTR attrs[4]

static uint8_t task = INVALID_TASK_ID, tries;
static void (*on_rx)(const uint8_t *, int);
static const char *out;
static int left;

static bStatus_t on_write(uint16_t conn, gattAttribute_t *a, uint8_t *data,
			uint16_t len, uint16_t offset, uint8_t method)
{
	if (a->type.len == ATT_BT_UUID_SIZE)
		return GATTServApp_ProcessCCCWriteReq(conn, a, data, len, offset,
					GATT_CLIENT_CFG_NOTIFY);
	on_rx(data, len);
	return SUCCESS;
}

static bStatus_t on_read(uint16_t conn, gattAttribute_t *a, uint8_t *data,
			uint16_t *len, uint16_t offset, uint16_t max, uint8_t method)
{
	if (a->type.len != ATT_BT_UUID_SIZE)
		return ATT_ERR_READ_NOT_PERMITTED;
	uint16_t v = GATTServApp_ReadCharCfg(conn, cccd);
	data[0] = v;
	data[1] = v >> 8;
	*len = 2;
	return SUCCESS;
}

static gattServiceCBs_t callbacks = { on_read, on_write, NULL };

static void link_changed(uint16_t conn, uint8_t change)
{
	if (conn != LOOPBACK_CONNHANDLE && (change == LINKDB_STATUS_UPDATE_REMOVED
			|| (change == LINKDB_STATUS_UPDATE_STATEFLAGS && !linkDB_Up(conn)))) {
		GATTServApp_InitCharCfg(conn, cccd);
		left = 0;
	}
}

static int send_chunk(uint16_t conn, int n)
{
	attHandleValueNoti_t noti = { .handle = TX_ATTR.handle, .len = n };
	noti.pValue = GATT_bm_alloc(conn, ATT_HANDLE_VALUE_NOTI, n, NULL, 0);
	if (!noti.pValue)
		return 0;
	memcpy(noti.pValue, out, n);
	// The stack owns the buffer once it has accepted it
	if (GATT_Notification(conn, &noti, FALSE) == SUCCESS)
		return 1;
	GATT_bm_free((gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI);
	return 0;
}

static uint16_t link_task(uint8_t id, uint16_t events)
{
	if (events & SYS_EVENT_MSG) {
		uint8_t *msg = tmos_msg_receive(task);
		if (msg)
			tmos_msg_deallocate(msg);
		return events ^ SYS_EVENT_MSG;
	}
	if (events & EV_SEND) {
		uint16_t conn;
		if (!radio_link(&conn)
				|| !(GATTServApp_ReadCharCfg(conn, cccd) & GATT_CLIENT_CFG_NOTIFY))
			left = 0;
		while (left) {
			int n = left < CHUNK ? left : CHUNK;
			if (!send_chunk(conn, n)) {
				// All buffers are taken: later, but not forever
				if (++tries > TRIES)
					left = 0;
				else
					tmos_start_task(task, EV_SEND, 16); // 10 ms
				break;
			}
			tries = 0;
			out += n;
			left -= n;
		}
		return events ^ EV_SEND;
	}
	return 0;
}

void link_send(const char *text, int len)
{
	out = text;
	left = len;
	tries = 0;
	tmos_set_event(task, EV_SEND);
}

int link_sending(void)
{
	return left > 0;
}

int link_up(void)
{
	uint16_t conn;
	return radio_link(&conn);
}

static int make_ad(uint8_t *ad)
{
	ad[0] = 2;
	ad[1] = GAP_ADTYPE_FLAGS;
	ad[2] = GAP_ADTYPE_FLAGS_GENERAL | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED;
	ad[3] = ATT_UUID_SIZE + 1;
	ad[4] = GAP_ADTYPE_128BIT_COMPLETE;
	memcpy(ad + 5, service_uuid, ATT_UUID_SIZE);
	return 5 + ATT_UUID_SIZE;
}

void link_open(const char *name)
{
	uint8_t more[31] = { 0, GAP_ADTYPE_LOCAL_NAME_COMPLETE, 'P', 'e', 't', ' ' };
	int n = strlen(name);
	memcpy(more + 6, name, n);
	more[0] = 5 + n;
	radio_phone(make_ad, more, 6 + n);
}

void link_init(void (*rx)(const uint8_t *, int))
{
	static uint8_t name[GAP_DEVICE_NAME_LEN] = "LED Badge Pets";
	uint8_t pairing = GAPBOND_PAIRING_MODE_NO_PAIRING;

	on_rx = rx;
	task = TMOS_ProcessEventRegister(link_task);
	GAPBondMgr_SetParameter(GAPBOND_PERI_PAIRING_MODE, sizeof(pairing), &pairing);
	GGS_SetParameter(GGS_DEVICE_NAME_ATT, sizeof("LED Badge Pets"), name);
	GATTServApp_InitCharCfg(INVALID_CONNHANDLE, cccd);
	linkDB_Register(link_changed);
	GATTServApp_RegisterService(attrs, GATT_NUM_ATTRS(attrs),
				GATT_MAX_ENCRYPT_KEY_SIZE, &callbacks);
}
