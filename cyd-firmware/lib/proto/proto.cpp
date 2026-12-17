#include "proto.h"
#include <string.h>

namespace proto {

uint8_t crc8(const uint8_t *d, size_t n) {
	uint8_t crc = 0;
	while (n--) {
		crc ^= *d++;
		for (int i = 0; i < 8; i++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
	}
	return crc;
}

size_t build_request(uint8_t cmd, const uint8_t *payload, size_t n, uint8_t *out) {
	if (n > MAX_PAYLOAD) return 0;
	out[0] = SYNC;
	out[1] = cmd;
	out[2] = (uint8_t)n;
	if (n) memcpy(&out[3], payload, n);
	out[3 + n] = crc8(&out[1], n + 2);
	return n + 4;
}

ReplyErr parse_reply(const uint8_t *buf, size_t n, Reply *r) {
	if (n < 4) return REPLY_BAD_LEN;
	if (buf[0] != SYNC) return REPLY_BAD_SYNC;
	size_t len = buf[2];
	if (len > MAX_PAYLOAD || n != len + 4) return REPLY_BAD_LEN;
	if (buf[n - 1] != crc8(&buf[1], len + 2)) return REPLY_BAD_CRC;
	r->status = buf[1];
	r->len = (uint8_t)len;
	if (len) memcpy(r->payload, &buf[3], len);
	return REPLY_OK;
}

static int hex_digit(char c) {
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

bool hex_decode(const char *s, uint8_t *out, size_t max, size_t *n) {
	size_t len = strlen(s);
	if (len == 0 || len % 2 || len / 2 > max) return false;
	for (size_t i = 0; i < len; i += 2) {
		int hi = hex_digit(s[i]), lo = hex_digit(s[i + 1]);
		if (hi < 0 || lo < 0) return false;
		out[i / 2] = (uint8_t)(hi << 4 | lo);
	}
	*n = len / 2;
	return true;
}

void hex_encode(const uint8_t *d, size_t n, char *out) {
	static const char H[] = "0123456789ABCDEF";
	for (size_t i = 0; i < n; i++) {
		out[2 * i] = H[d[i] >> 4];
		out[2 * i + 1] = H[d[i] & 0x0F];
	}
	out[2 * n] = '\0';
}

}  // namespace proto
