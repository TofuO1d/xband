#include "status_led.h"

#include <stdbool.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "app_config.h"

static const struct device *const led_gpio = DEVICE_DT_GET(STATUS_LED_GPIO_NODE);
static struct k_work_delayable blink_work;
static bool led_initialized;
static bool led_connected;
static bool blink_state;

static void led_set(bool on)
{
#if STATUS_LED_ACTIVE_HIGH
	gpio_pin_set(led_gpio, STATUS_LED_PIN, on ? 1 : 0);
#else
	gpio_pin_set(led_gpio, STATUS_LED_PIN, on ? 0 : 1);
#endif
}

static void blink_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	if (led_connected || !led_initialized) {
		return;
	}

	blink_state = !blink_state;
	led_set(blink_state);
	k_work_schedule(&blink_work, K_MSEC(STATUS_LED_BLINK_MS));
}

int xband_status_led_init(void)
{
	int err;

	if (!device_is_ready(led_gpio)) {
		printk("Status LED GPIO device is not ready\n");
		return -ENODEV;
	}

	err = gpio_pin_configure(led_gpio, STATUS_LED_PIN, GPIO_OUTPUT_INACTIVE);
	if (err) {
		printk("Status LED configure failed: %d\n", err);
		return err;
	}

	k_work_init_delayable(&blink_work, blink_work_handler);
	led_initialized = true;
	xband_status_led_set_connected(false);
	return 0;
}

void xband_status_led_set_connected(bool connected)
{
	if (!led_initialized) {
		return;
	}

	led_connected = connected;
	k_work_cancel_delayable(&blink_work);

	if (connected) {
		led_set(true);
		return;
	}

	blink_state = false;
	led_set(false);
	k_work_schedule(&blink_work, K_NO_WAIT);
}
