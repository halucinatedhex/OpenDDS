/* CYD <-> ATmega16 link protocol. See proto.h.
 * This file is part of cyd-dds, GPL-3.0 (fork of avr_dds_20). */
#include "proto.h"

uint8_t crc8(const uint8_t *d, uint8_t n) {
	uint8_t crc = 0;
	while (n--) {
		crc ^= *d++;
		for (uint8_t i = 0; i < 8; i++)
			crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
	}
	return crc;
}

static uint8_t reply(uint8_t *rep, uint8_t status, uint8_t len) {
	rep[0] = PROTO_SYNC;
	rep[1] = status;
	rep[2] = len;
	rep[3 + len] = crc8(&rep[1], (uint8_t)(len + 2));
	return (uint8_t)(len + 4);
}

/* Expected payload length for each command, or -1 for unknown commands.
 * LOAD_TABLE is variable (2..65) and checked separately. */
static int8_t expected_len(uint8_t cmd) {
	switch (cmd) {
	case CMD_PING:     return 0;
	case CMD_SET_INC:  return 4;
	case CMD_SEL_WAVE: return 1;
	case CMD_RUN:      return 1;
	case CMD_STOP:     return 1;
	case CMD_SET_DAC:  return 1;
	case CMD_SET_HS:   return 3;
	case CMD_LCD:      return 17;
	case CMD_STATUS:   return 0;
	case CMD_POT_STEP: return 3;
	case CMD_ENTER_BOOT: return 0;
	default:           return -1;
	}
}

uint8_t proto_handle(const uint8_t *req, uint8_t n, uint8_t *rep, const struct dds_ops *ops) {
	if (n < 4 || req[0] != PROTO_SYNC || req[2] > PROTO_MAX_PAYLOAD || n != (uint8_t)(req[2] + 4))
		return reply(rep, ST_BAD_LEN, 0);
	uint8_t cmd = req[1], len = req[2];
	const uint8_t *p = &req[3];
	if (req[n - 1] != crc8(&req[1], (uint8_t)(len + 2)))
		return reply(rep, ST_BAD_CRC, 0);

	if (cmd == CMD_LOAD_TABLE) {
		if (len < 2) return reply(rep, ST_BAD_LEN, 0);
	} else {
		int8_t want = expected_len(cmd);
		if (want < 0) return reply(rep, ST_BAD_CMD, 0);
		if (want != len) return reply(rep, ST_BAD_LEN, 0);
	}

	switch (cmd) {
	case CMD_PING:
		rep[3] = PROTO_VERSION; rep[4] = FW_MAJOR; rep[5] = FW_MINOR;
		return reply(rep, ST_OK, 3);
	case CMD_SET_INC:
		ops->set_inc((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
		break;
	case CMD_SEL_WAVE:
		if (p[0] >= WAVE_COUNT) return reply(rep, ST_BAD_ARG, 0);
		ops->sel_wave(p[0]);
		break;
	case CMD_LOAD_TABLE: {
		uint8_t count = (uint8_t)(len - 1);
		if ((uint16_t)p[0] + count > 256) return reply(rep, ST_BAD_ARG, 0);
		ops->load_table(p[0], &p[1], count);
		break;
	}
	case CMD_RUN:
		if (p[0] > 1) return reply(rep, ST_BAD_ARG, 0);
		ops->run(p[0]);
		break;
	case CMD_STOP:
		ops->stop(p[0]);
		break;
	case CMD_SET_DAC:
		if (!ops->set_dac(p[0])) return reply(rep, ST_BAD_ARG, 0);
		break;
	case CMD_SET_HS:
		if (p[0] > 5) return reply(rep, ST_BAD_ARG, 0);
		ops->set_hs(p[0], (uint16_t)(p[1] | (p[2] << 8)));
		break;
	case CMD_LCD:
		if (p[0] > 1) return reply(rep, ST_BAD_ARG, 0);
		ops->lcd(p[0], (const char *)&p[1]);
		break;
	case CMD_STATUS:
		ops->status(&rep[3]);
		return reply(rep, ST_OK, STATUS_LEN);
	case CMD_POT_STEP:
		if (p[0] > 1 || p[1] > 1 || p[2] == 0 || p[2] > 127) return reply(rep, ST_BAD_ARG, 0);
		ops->pot_step(p[0], p[1], p[2]);
		break;
	case CMD_ENTER_BOOT:
		ops->enter_boot();
		break;
	}
	return reply(rep, ST_OK, 0);
}
