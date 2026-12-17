// CYD side of the CYD <-> ATmega16 link protocol (frames, CRC, hex). Host-testable.
// Request: 0xA5, cmd, len, payload, crc8. Reply: 0xA5, status, len, payload, crc8.
// CRC-8 poly 0x07, init 0, over everything after the sync byte.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace proto {

constexpr uint8_t SYNC = 0xA5;
constexpr size_t MAX_PAYLOAD = 65;
constexpr size_t MAX_FRAME = MAX_PAYLOAD + 4;

enum Status : uint8_t { ST_OK = 0, ST_BAD_CRC = 1, ST_BAD_CMD = 2, ST_BAD_LEN = 3, ST_BAD_ARG = 4 };

enum Cmd : uint8_t {
	CMD_PING = 0x01, CMD_SET_INC = 0x02, CMD_SEL_WAVE = 0x03, CMD_LOAD_TABLE = 0x04, CMD_RUN = 0x05,
	CMD_STOP = 0x06, CMD_SET_DAC = 0x07, CMD_SET_HS = 0x08, CMD_LCD = 0x09, CMD_STATUS = 0x0A,
	CMD_POT_STEP = 0x0B
};

struct Reply {
	uint8_t status;
	uint8_t len;
	uint8_t payload[MAX_PAYLOAD];
};

enum ReplyErr { REPLY_OK, REPLY_BAD_SYNC, REPLY_BAD_LEN, REPLY_BAD_CRC };

// Result of one link exchange (link.cpp on the device, fakes in tests)
enum LinkErr { LINK_OK, LINK_NO_ACK, LINK_NO_REPLY, LINK_BAD_REPLY };

uint8_t crc8(const uint8_t *d, size_t n);
// Writes the request frame to out (MAX_FRAME bytes). Returns its length, or 0 if n > MAX_PAYLOAD.
size_t build_request(uint8_t cmd, const uint8_t *payload, size_t n, uint8_t *out);
ReplyErr parse_reply(const uint8_t *buf, size_t n, Reply *r);
// Hex text <-> bytes. hex_decode accepts upper/lower case, rejects odd length, empty input, bad digits, > max bytes.
bool hex_decode(const char *s, uint8_t *out, size_t max, size_t *n);
void hex_encode(const uint8_t *d, size_t n, char *out);   // uppercase, NUL-terminated; out needs 2n+1

}  // namespace proto
