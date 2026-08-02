#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "app_config.h"
#include "ble_band.h"
#include "motor.h"
#include "protocol.h"
#include "status_led.h"

/* This produces believable test values without requiring real sensors yet. */
static void make_sample(struct xband_health_sample *sample)
{
	static uint8_t step;
	static uint8_t battery = 96;

	sample->heart_rate = 60 + (step % 41);
	sample->spo2 = 95 + (step % 5);
	sample->body_temperature_centi = 3600 + ((step * 7) % 151);
	sample->battery = battery;
	sample->worn = 1;
	sample->status = battery < 20 ? XBAND_STATUS_LOW_BATTERY : XBAND_STATUS_NORMAL;

	step++;
	if ((step % 6) == 0 && battery > 0) {
		battery--;
	}
}

int main(void)
{
	int err;
	uint8_t frame[XBAND_PROTOCOL_MAX_FRAME_SIZE];
	size_t frame_len;
	struct xband_health_sample sample;

	printk("Starting %s health band simulator\n", XBAND_DEVICE_NAME);

	err = xband_motor_init();
	if (err) {
		printk("Motor init failed: %d\n", err);
	}

	err = xband_status_led_init();
	if (err) {
		printk("Status LED init failed: %d\n", err);
	}

	err = xband_ble_init();
	if (err) {
		printk("BLE init failed: %d\n", err);
		return 0;
	}

	while (1) {
		/* Only send after the gateway subscribes to Notify on FFE1. */
		if (xband_ble_notify_ready()) {
			make_sample(&sample);

			err = xband_protocol_pack_health(&sample, frame, sizeof(frame), &frame_len);
			if (err) {
				printk("Health frame pack failed: %d\n", err);
			} else {
				err = xband_ble_notify(frame, frame_len);
				if (err) {
					printk("Health notify failed: %d\n", err);
				} else {
					printk("Health notify: hr=%u spo2=%u temp=%d.%02dC battery=%u worn=%u status=%u len=%u\n",
					       sample.heart_rate,
					       sample.spo2,
					       sample.body_temperature_centi / 100,
					       sample.body_temperature_centi % 100,
					       sample.battery,
					       sample.worn,
					       sample.status,
					       (unsigned int)frame_len);
				}
			}
		}

		k_msleep(XBAND_REPORT_INTERVAL_MS);
	}
}


