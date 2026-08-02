#include "motor.h"

#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "app_config.h"

static const struct device *const motor_gpio = DEVICE_DT_GET(MOTOR_GPIO_NODE);
static struct k_work_delayable motor_work;
static uint8_t motor_step;
static bool long_pulse;

static void motor_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	if (long_pulse) {
		if (motor_step == 0) {
			gpio_pin_set(motor_gpio, MOTOR_PIN, 1);
			motor_step = 1;
			k_work_schedule(&motor_work, K_MSEC(MOTOR_DISCONNECT_PULSE_MS));
		} else {
			gpio_pin_set(motor_gpio, MOTOR_PIN, 0);
			motor_step = 0;
			long_pulse = false;
		}
		return;
	}

	switch (motor_step) {
	case 0:
		gpio_pin_set(motor_gpio, MOTOR_PIN, 1);
		motor_step++;
		k_work_schedule(&motor_work, K_MSEC(MOTOR_PULSE_MS));
		break;
	case 1:
		gpio_pin_set(motor_gpio, MOTOR_PIN, 0);
		motor_step++;
		k_work_schedule(&motor_work, K_MSEC(MOTOR_GAP_MS));
		break;
	case 2:
		gpio_pin_set(motor_gpio, MOTOR_PIN, 1);
		motor_step++;
		k_work_schedule(&motor_work, K_MSEC(MOTOR_PULSE_MS));
		break;
	default:
		gpio_pin_set(motor_gpio, MOTOR_PIN, 0);
		motor_step = 0;
		break;
	}
}

int xband_motor_init(void)
{
	int err;

	if (!device_is_ready(motor_gpio)) {
		printk("Motor GPIO device is not ready\n");
		return -ENODEV;
	}

	err = gpio_pin_configure(motor_gpio, MOTOR_PIN, GPIO_OUTPUT_INACTIVE);
	if (err) {
		printk("Motor GPIO configure failed: %d\n", err);
		return err;
	}

	k_work_init_delayable(&motor_work, motor_work_handler);
	return 0;
}

void xband_motor_connected_pattern(void)
{
	motor_step = 0;
	long_pulse = false;
	k_work_cancel_delayable(&motor_work);
	k_work_schedule(&motor_work, K_NO_WAIT);
}

void xband_motor_disconnected_pattern(void)
{
	motor_step = 0;
	long_pulse = true;
	k_work_cancel_delayable(&motor_work);
	k_work_schedule(&motor_work, K_NO_WAIT);
}
