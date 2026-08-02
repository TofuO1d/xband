#ifndef STATUS_LED_H_
#define STATUS_LED_H_

#include <stdbool.h>

int xband_status_led_init(void);
void xband_status_led_set_connected(bool connected);

#endif /* STATUS_LED_H_ */

