#ifndef BLE_BAND_H_
#define BLE_BAND_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

int xband_ble_init(void);
bool xband_ble_notify_ready(void);
int xband_ble_notify(const uint8_t *data, size_t len);

#endif /* BLE_BAND_H_ */
