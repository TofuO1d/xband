#ifndef PROTOCOL_H_
#define PROTOCOL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XBAND_PROTOCOL_MAX_PAYLOAD_SIZE 32
#define XBAND_PROTOCOL_HEADER_SIZE 12
#define XBAND_PROTOCOL_CRC_SIZE 2
#define XBAND_PROTOCOL_MAX_FRAME_SIZE \
	(XBAND_PROTOCOL_HEADER_SIZE + XBAND_PROTOCOL_MAX_PAYLOAD_SIZE + XBAND_PROTOCOL_CRC_SIZE)

#define XBAND_FRAME_TYPE_HEARTBEAT 0x01
#define XBAND_FRAME_TYPE_ENVIRONMENT 0x10
#define XBAND_FRAME_TYPE_HEALTH 0x11
#define XBAND_FRAME_TYPE_GATEWAY_COMMAND 0x20
#define XBAND_FRAME_TYPE_COMMAND_REPLY 0x21

#define XBAND_STATUS_NORMAL 0
#define XBAND_STATUS_LOW_BATTERY 1
#define XBAND_STATUS_ABNORMAL 2

struct xband_health_sample {
	uint8_t heart_rate;
	uint8_t spo2;
	int16_t body_temperature_centi;
	uint8_t battery;
	uint8_t worn;
	uint8_t status;
};

struct xband_frame_info {
	uint32_t device_id;
	uint8_t type;
	uint16_t seq;
	uint16_t payload_len;
};

int xband_protocol_pack_health(const struct xband_health_sample *sample,
				       uint8_t *out,
				       size_t out_size,
				       size_t *out_len);

bool xband_protocol_validate_frame(const uint8_t *frame,
					 size_t frame_len,
					 struct xband_frame_info *info);

#endif /* PROTOCOL_H_ */
