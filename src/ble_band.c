#include "ble_band.h"

#include <errno.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "app_config.h"
#include "motor.h"
#include "protocol.h"
#include "status_led.h"

static int start_advertising(void);

static struct bt_conn *current_conn;
static bool notify_enabled;
static struct k_work_delayable adv_restart_work;

/* Gateway wearable marker: "XB" followed by the local BLE MAC in display order. */
static uint8_t manufacturer_data[8] = {
	'X', 'B', 0, 0, 0, 0, 0, 0,
};

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, XBAND_DEVICE_NAME, sizeof(XBAND_DEVICE_NAME) - 1),
	BT_DATA(BT_DATA_MANUFACTURER_DATA, manufacturer_data, sizeof(manufacturer_data)),
};

static void adv_restart_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)start_advertising();
}

static void update_manufacturer_data_from_identity(void)
{
	bt_addr_le_t addrs[CONFIG_BT_ID_MAX];
	size_t count = ARRAY_SIZE(addrs);
	char addr_str[BT_ADDR_LE_STR_LEN];

	bt_id_get(addrs, &count);
	if (count == 0) {
		printk("No BLE identity address available\n");
		return;
	}

	bt_addr_le_to_str(&addrs[0], addr_str, sizeof(addr_str));

	manufacturer_data[0] = 'X';
	manufacturer_data[1] = 'B';
	for (uint8_t i = 0; i < 6; i++) {
		/* Zephyr stores bt_addr_t LSB first; advertising must match the displayed MAC order. */
		manufacturer_data[2 + i] = addrs[0].a.val[5 - i];
	}

	printk("BLE identity: %s\n", addr_str);
	printk("Manufacturer data: %02X %02X %02X %02X %02X %02X %02X %02X\n",
	       manufacturer_data[0], manufacturer_data[1], manufacturer_data[2], manufacturer_data[3],
	       manufacturer_data[4], manufacturer_data[5], manufacturer_data[6], manufacturer_data[7]);
}

static void dump_bytes(const uint8_t *data, uint16_t len)
{
	for (uint16_t i = 0; i < len; i++) {
		printk("%02X", data[i]);
		if (i + 1 < len) {
			printk(" ");
		}
	}
	printk("\n");
}

static ssize_t write_cb(struct bt_conn *conn,
			       const struct bt_gatt_attr *attr,
			       const void *buf,
			       uint16_t len,
			       uint16_t offset,
			       uint8_t flags)
{
	struct xband_frame_info info;

	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);

	if (offset != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
	}

	printk("Gateway write %u bytes: ", len);
	dump_bytes(buf, len);

	if (xband_protocol_validate_frame(buf, len, &info)) {
		printk("Valid downlink frame: dev_id=0x%08X type=0x%02X seq=%u payload_len=%u\n",
		       info.device_id,
		       info.type,
		       info.seq,
		       info.payload_len);
	} else {
		printk("Downlink is not a complete Xmonitor frame, kept as raw command bytes\n");
	}

	return len;
}

static void ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);

	notify_enabled = (value == BT_GATT_CCC_NOTIFY);
	printk("Notify %s\n", notify_enabled ? "enabled" : "disabled");
}

/* FFE1 is the uplink Notify channel. FFE2 is the gateway downlink Write channel. */
BT_GATT_SERVICE_DEFINE(xband_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_DECLARE_16(0xFFE0)),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_16(0xFFE1),
			       BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_NONE,
			       NULL, NULL, NULL),
	BT_GATT_CCC(ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_16(0xFFE2),
			       BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
			       BT_GATT_PERM_WRITE,
			       NULL, write_cb, NULL)
);

static void connected(struct bt_conn *conn, uint8_t err)
{
	char addr[BT_ADDR_LE_STR_LEN];
	int sec_err;

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

	if (err) {
		printk("Connection failed from %s, err %u\n", addr, err);
		return;
	}

	(void)k_work_cancel_delayable(&adv_restart_work);
	current_conn = bt_conn_ref(conn);
	printk("Connected: %s\n", addr);
	xband_status_led_set_connected(true);
	xband_motor_connected_pattern();

	sec_err = bt_conn_set_security(conn, BT_SECURITY_L2);
	if (sec_err) {
		printk("Security request failed: %d\n", sec_err);
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	printk("Disconnected: %s, reason 0x%02X\n", addr, reason);

	if (current_conn != NULL) {
		bt_conn_unref(current_conn);
		current_conn = NULL;
	}

	notify_enabled = false;
	xband_status_led_set_connected(false);
	xband_motor_disconnected_pattern();
	/* Restart advertising outside the disconnect callback to avoid controller-busy timing. */
	(void)k_work_reschedule(&adv_restart_work, K_MSEC(300));
	printk("Advertising restart scheduled\n");
}

static void security_changed(struct bt_conn *conn,
			     bt_security_t level,
			     enum bt_security_err err)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	if (err) {
		printk("Security failed: %s level %u err %d\n", addr, level, err);
	} else {
		printk("Security changed: %s level %u\n", addr, level);
	}
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
	.security_changed = security_changed,
};

static void auth_passkey_display(struct bt_conn *conn, unsigned int passkey)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	printk("Passkey for %s: %06u\n", addr, passkey);
}

static void auth_cancel(struct bt_conn *conn)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));
	printk("Pairing cancelled: %s\n", addr);
}

static struct bt_conn_auth_cb auth_callbacks = {
	.passkey_display = auth_passkey_display,
	.cancel = auth_cancel,
};

static int start_advertising(void)
{
	int err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), NULL, 0);

	if (err == -EALREADY) {
		return 0;
	}

	if (err) {
		printk("Advertising failed to start: %d\n", err);
		return err;
	}

	printk("Advertising as %s\n", XBAND_DEVICE_NAME);
	return 0;
}

int xband_ble_init(void)
{
	int err;

	k_work_init_delayable(&adv_restart_work, adv_restart_work_handler);

	err = bt_conn_auth_cb_register(&auth_callbacks);
	if (err) {
		printk("Auth callback register failed: %d\n", err);
		return err;
	}

	err = bt_enable(NULL);
	if (err) {
		printk("Bluetooth init failed: %d\n", err);
		return err;
	}

	err = bt_set_name(XBAND_DEVICE_NAME);
	if (err) {
		printk("Bluetooth name set failed: %d\n", err);
		return err;
	}

#if defined(CONFIG_BT_SETTINGS)
	err = settings_load();
	if (err) {
		printk("Settings load failed: %d\n", err);
		return err;
	}
	printk("Bluetooth settings loaded\n");
#endif

	update_manufacturer_data_from_identity();

#if defined(CONFIG_BT_FIXED_PASSKEY)
	err = bt_passkey_set(XBAND_PAIRING_PASSKEY);
	if (err) {
		printk("Fixed passkey set failed: %d\n", err);
		return err;
	}
	printk("Pairing passkey: %06u\n", XBAND_PAIRING_PASSKEY);
#endif

	return start_advertising();
}

bool xband_ble_notify_ready(void)
{
	return current_conn != NULL && notify_enabled;
}

int xband_ble_notify(const uint8_t *data, size_t len)
{
	if (current_conn == NULL) {
		return -ENOTCONN;
	}

	if (!notify_enabled) {
		return -EACCES;
	}

	return bt_gatt_notify(current_conn, &xband_svc.attrs[2], data, len);
}





