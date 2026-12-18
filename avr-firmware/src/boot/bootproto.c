/* ATmega16 bootloader frame handling. See bootproto.h. Part of cyd-dds, GPL-3.0. */
#include "bootproto.h"   /* relative includes: the CYD's native tests compile this file too */
#include <string.h>
#include "../proto.h"

uint16_t crc16_update(uint16_t crc, uint8_t b) {
	/* CRC-16/CCITT-FALSE without a table or a bit loop: ~20 cycles a byte, so 14 KB takes ~18 ms at 16 MHz,
	 * well inside the CYD's 100 ms reply timeout */
	crc = (uint16_t)((crc >> 8) | (crc << 8));
	crc ^= b;
	crc ^= (uint16_t)((crc & 0xFF) >> 4);
	crc ^= (uint16_t)(crc << 12);
	crc ^= (uint16_t)((crc & 0xFF) << 5);
	return crc;
}

uint16_t boot_crc(const struct boot_flash *f, uint16_t len) {
	uint16_t c = 0xFFFF;
	for (uint16_t a = 0; a < len; a++) c = crc16_update(c, f->read(a));
	return c;
}

static uint16_t rd16(const struct boot_flash *f, uint16_t a) {
	return (uint16_t)(f->read(a) | (f->read((uint16_t)(a + 1)) << 8));
}

uint8_t boot_app_valid(const struct boot_flash *f) {
	uint16_t len = rd16(f, BOOT_TRAILER);
	if (len == 0 || len > BOOT_APP_MAX) return 0;
	return boot_crc(f, len) == rd16(f, BOOT_TRAILER + 2);
}

void boot_init(struct boot_state *s) {
	memset(s->page, 0xFF, sizeof s->page);
	s->next = 0;
	s->run = 0;
}

static uint8_t reply(uint8_t *rep, uint8_t status, uint8_t len) {
	rep[0] = PROTO_SYNC;
	rep[1] = status;
	rep[2] = len;
	rep[3 + len] = crc8(&rep[1], (uint8_t)(len + 2));
	return (uint8_t)(len + 4);
}

static uint8_t write_chunk(const uint8_t *p, struct boot_state *s, const struct boot_flash *f) {
	uint8_t c = p[0];
	if (c >= BOOT_CHUNKS) return ST_BAD_ARG;
	if (s->next && c == (uint8_t)(s->next - 1)) return ST_OK;   /* a retry after a lost reply: already have it */
	uint8_t later_page = !(c & 1) && !(s->next & 1) && c > s->next;
	if (c != s->next && !later_page) return ST_BAD_ARG;
	memcpy(&s->page[(c & 1) * BOOT_CHUNK], &p[1], BOOT_CHUNK);
	if (c & 1) {
		f->page_write((uint16_t)((c >> 1) * BOOT_PAGE), s->page);
		memset(s->page, 0xFF, sizeof s->page);
	}
	s->next = (uint8_t)(c + 1);
	return ST_OK;
}

uint8_t boot_handle(const uint8_t *req, uint8_t n, uint8_t *rep, struct boot_state *s, const struct boot_flash *f) {
	if (n < 4 || req[0] != PROTO_SYNC || req[2] > PROTO_MAX_PAYLOAD || n != (uint8_t)(req[2] + 4))
		return reply(rep, ST_BAD_LEN, 0);
	uint8_t cmd = req[1], len = req[2];
	const uint8_t *p = &req[3];
	if (req[n - 1] != crc8(&req[1], (uint8_t)(len + 2))) return reply(rep, ST_BAD_CRC, 0);

	switch (cmd) {
	case CMD_PING:
		if (len) return reply(rep, ST_BAD_LEN, 0);
		rep[3] = PROTO_VERSION; rep[4] = 0; rep[5] = 0;   /* 0.0: the bootloader, waiting for an application */
		return reply(rep, ST_OK, 3);
	case CMD_BOOT_INFO: {
		if (len) return reply(rep, ST_BAD_LEN, 0);
		rep[3] = BOOT_VERSION;
		rep[4] = BOOT_PAGE / 2;
		rep[5] = (uint8_t)BOOT_APP_MAX; rep[6] = (uint8_t)(BOOT_APP_MAX >> 8);
		rep[7] = boot_app_valid(f);
		for (uint8_t i = 0; i < 4; i++) rep[8 + i] = f->read((uint16_t)(BOOT_TRAILER + i));
		return reply(rep, ST_OK, BOOT_INFO_LEN);
	}
	case CMD_BOOT_ERASE: {
		if (len) return reply(rep, ST_BAD_LEN, 0);
		uint8_t blank[BOOT_PAGE];
		memset(blank, 0xFF, sizeof blank);
		f->page_write((uint16_t)(BOOT_APP_SIZE - BOOT_PAGE), blank);   /* the trailer goes first */
		boot_init(s);
		return reply(rep, ST_OK, 0);
	}
	case CMD_BOOT_WRITE:
		if (len != 1 + BOOT_CHUNK) return reply(rep, ST_BAD_LEN, 0);
		return reply(rep, write_chunk(p, s, f), 0);
	case CMD_BOOT_CRC: {
		if (len != 2) return reply(rep, ST_BAD_LEN, 0);
		uint16_t l = (uint16_t)(p[0] | (p[1] << 8));
		if (l > BOOT_APP_SIZE) return reply(rep, ST_BAD_ARG, 0);
		uint16_t c = boot_crc(f, l);
		rep[3] = (uint8_t)c; rep[4] = (uint8_t)(c >> 8);
		return reply(rep, ST_OK, 2);
	}
	case CMD_BOOT_RUN:
		if (len) return reply(rep, ST_BAD_LEN, 0);
		if (!boot_app_valid(f)) return reply(rep, ST_BAD_ARG, 0);
		s->run = 1;
		return reply(rep, ST_OK, 0);
	default:
		return reply(rep, ST_BAD_CMD, 0);
	}
}
