#include "protocol.h"

#include "app_config.h"

#include <errno.h>

#define SOF0 0xAA
#define SOF1 0x55
#define PROTOCOL_VERSION 0x01
#define HEALTH_PAYLOAD_LEN 7

static uint16_t tx_seq;

static void put_u16_be(uint8_t *dst, uint16_t value)
{
	dst[0] = (uint8_t)(value >> 8);
	dst[1] = (uint8_t)value;
}

static void put_i16_be(uint8_t *dst, int16_t value)
{
	put_u16_be(dst, (uint16_t)value);
}

static void put_u32_be(uint8_t *dst, uint32_t value)
{
	dst[0] = (uint8_t)(value >> 24);
	dst[1] = (uint8_t)(value >> 16);
	dst[2] = (uint8_t)(value >> 8);
	dst[3] = (uint8_t)value;
}

static uint16_t get_u16_be(const uint8_t *src)
{
	return ((uint16_t)src[0] << 8) | src[1];
}

static uint32_t get_u32_be(const uint8_t *src)
{
	return ((uint32_t)src[0] << 24) |
	       ((uint32_t)src[1] << 16) |
	       ((uint32_t)src[2] << 8) |
	       src[3];
}

/* CRC covers VER through PAYLOAD, not SOF or the CRC field itself. */
static uint16_t crc16_ccitt_false(const uint8_t *data, size_t len)
{
	uint16_t crc = 0xFFFF;

	for (size_t i = 0; i < len; i++) {
		crc ^= (uint16_t)data[i] << 8;
		for (uint8_t bit = 0; bit < 8; bit++) {
			if (crc & 0x8000) {
				crc = (uint16_t)((crc << 1) ^ 0x1021);
			} else {
				crc <<= 1;
			}
		}
	}

	return crc;
}

static int pack_frame(uint8_t type,
		      const uint8_t *payload,
		      uint16_t payload_len,
		      uint8_t *out,
		      size_t out_size,
		      size_t *out_len)
{
	uint16_t crc;
	size_t frame_len = XBAND_PROTOCOL_HEADER_SIZE + payload_len + XBAND_PROTOCOL_CRC_SIZE;

	if (out == NULL || out_len == NULL || payload == NULL) {
		return -EINVAL;
	}

	if (out_size < frame_len) {
		return -ENOMEM;
	}

	out[0] = SOF0;
	out[1] = SOF1;
	out[2] = PROTOCOL_VERSION;
	put_u32_be(&out[3], XBAND_DEVICE_ID);
	out[7] = type;
	put_u16_be(&out[8], tx_seq++);
	put_u16_be(&out[10], payload_len);

	for (uint16_t i = 0; i < payload_len; i++) {
		out[XBAND_PROTOCOL_HEADER_SIZE + i] = payload[i];
	}

	crc = crc16_ccitt_false(&out[2], 10 + payload_len);
	put_u16_be(&out[XBAND_PROTOCOL_HEADER_SIZE + payload_len], crc);

	*out_len = frame_len;
	return 0;
}

int xband_protocol_pack_health(const struct xband_health_sample *sample,
				       uint8_t *out,
				       size_t out_size,
				       size_t *out_len)
{
	uint8_t payload[HEALTH_PAYLOAD_LEN];

	if (sample == NULL) {
		return -EINVAL;
	}

	payload[0] = sample->heart_rate;
	payload[1] = sample->spo2;
	put_i16_be(&payload[2], sample->body_temperature_centi);
	payload[4] = sample->battery;
	payload[5] = sample->worn;
	payload[6] = sample->status;

	return pack_frame(XBAND_FRAME_TYPE_HEALTH,
			  payload,
			  sizeof(payload),
			  out,
			  out_size,
			  out_len);
}

bool xband_protocol_validate_frame(const uint8_t *frame,
					 size_t frame_len,
					 struct xband_frame_info *info)
{
	uint16_t payload_len;
	uint16_t expected_crc;
	uint16_t actual_crc;
	size_t expected_len;

	if (frame == NULL || frame_len < XBAND_PROTOCOL_HEADER_SIZE + XBAND_PROTOCOL_CRC_SIZE) {
		return false;
	}

	if (frame[0] != SOF0 || frame[1] != SOF1 || frame[2] != PROTOCOL_VERSION) {
		return false;
	}

	payload_len = get_u16_be(&frame[10]);
	expected_len = XBAND_PROTOCOL_HEADER_SIZE + payload_len + XBAND_PROTOCOL_CRC_SIZE;
	if (frame_len != expected_len) {
		return false;
	}

	expected_crc = get_u16_be(&frame[XBAND_PROTOCOL_HEADER_SIZE + payload_len]);
	actual_crc = crc16_ccitt_false(&frame[2], 10 + payload_len);
	if (actual_crc != expected_crc) {
		return false;
	}

	if (info != NULL) {
		info->device_id = get_u32_be(&frame[3]);
		info->type = frame[7];
		info->seq = get_u16_be(&frame[8]);
		info->payload_len = payload_len;
	}

	return true;
}


