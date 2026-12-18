#include "avrupd.h"
#include <string.h>

namespace avrupd {

uint16_t crc16(const uint8_t *d, size_t n) {
	uint16_t c = 0xFFFF;
	for (size_t i = 0; i < n; i++) {
		c = (uint16_t)((c >> 8) | (c << 8));
		c ^= d[i];
		c ^= (uint16_t)((c & 0xFF) >> 4);
		c ^= (uint16_t)(c << 12);
		c ^= (uint16_t)((c & 0xFF) << 5);
	}
	return c;
}

namespace {

constexpr uint16_t TRAILER = APP_SIZE - 4;   // len u16 LE, crc16 u16 LE
constexpr int TRIES = 5;

struct Run {
	const uint8_t *img;
	size_t n;
	const Env &env;
	std::string *why;
	uint8_t trailer[4];

	bool fail(const std::string &w) {
		if (why) *why = w;
		return false;
	}

	// one command, retried on link errors; true with r filled when the AVR answered
	bool call(uint8_t cmd, const uint8_t *p, size_t len, proto::Reply *r, int tries = TRIES) {
		for (int i = 0; i < tries; i++) {
			if (env.link(cmd, p, len, r) == proto::LINK_OK) return true;
			env.sleep(20);
		}
		return false;
	}

	uint8_t byte_at(uint32_t a) const {
		if (a < n) return img[a];
		if (a >= TRAILER && a < APP_SIZE) return trailer[a - TRAILER];
		return 0xFF;
	}

	bool in_bootloader(bool *yes) {   // PING answers 0.0 from the bootloader
		proto::Reply r;
		if (!call(proto::CMD_PING, nullptr, 0, &r)) return false;
		*yes = r.status == proto::ST_OK && r.len == 3 && r.payload[1] == 0 && r.payload[2] == 0;
		return true;
	}

	bool enter() {
		bool boot = false;
		if (!in_bootloader(&boot)) return fail("The AVR isn't answering.");
		if (boot) return true;   // e.g. an earlier update was cut off
		proto::Reply r;
		if (!call(CMD_ENTER_BOOT, nullptr, 0, &r)) return fail("The AVR isn't answering.");
		if (r.status == proto::ST_BAD_CMD)
			return fail("The AVR's firmware predates updates: install the AVR bootloader once with the USBasp "
			            "(docs/install.md).");
		env.sleep(200);   // a watchdog reset, then the bootloader
		for (int i = 0; i < 30; i++) {
			if (env.link(CMD_BOOT_INFO, nullptr, 0, &r) == proto::LINK_OK) {
				if (r.status == proto::ST_OK) return true;
				if (r.status == proto::ST_BAD_CMD)   // the application answered again: it just restarted
					return fail("The AVR bootloader isn't installed: install it once with the USBasp "
					            "(docs/install.md).");
			}
			env.sleep(100);
		}
		return fail("The AVR didn't come back in its bootloader.");
	}

	bool info() {
		proto::Reply r;
		if (!call(CMD_BOOT_INFO, nullptr, 0, &r) || r.status != proto::ST_OK || r.len < 9)
			return fail("The AVR bootloader didn't answer BOOT_INFO.");
		uint16_t app_max = (uint16_t)(r.payload[2] | (r.payload[3] << 8));
		if (r.payload[1] != CHUNK || app_max != APP_MAX)
			return fail("The AVR bootloader's layout doesn't match this firmware.");
		return true;
	}

	bool chunk(uint8_t c) {
		uint8_t p[1 + CHUNK];
		p[0] = c;
		for (int i = 0; i < CHUNK; i++) p[1 + i] = byte_at((uint32_t)c * CHUNK + i);
		proto::Reply r;
		if (!call(CMD_BOOT_WRITE, p, sizeof p, &r)) return fail("The AVR stopped answering during the write.");
		if (r.status != proto::ST_OK) return fail("The AVR bootloader refused a block.");
		return true;
	}

	bool write() {
		proto::Reply r;
		if (!call(CMD_BOOT_ERASE, nullptr, 0, &r) || r.status != proto::ST_OK)
			return fail("The AVR bootloader couldn't erase the old application.");
		const unsigned pages = (unsigned)((n + PAGE - 1) / PAGE), last = APP_SIZE / PAGE - 1;
		const unsigned total = pages < last ? pages + 1 : pages;
		unsigned done = 0;
		for (unsigned pg = 0; pg <= last; pg++) {
			if (pg >= pages && pg != last) continue;   // blank pages are left erased; the trailer page is last
			if (!chunk((uint8_t)(pg * 2)) || !chunk((uint8_t)(pg * 2 + 1))) return false;
			done++;
			if (env.progress) env.progress((int)(done * 100 / total));
		}
		return true;
	}

	bool check_and_run() {
		uint8_t l[2] = {(uint8_t)n, (uint8_t)(n >> 8)};
		proto::Reply r;
		if (!call(CMD_BOOT_CRC, l, 2, &r) || r.status != proto::ST_OK || r.len != 2)
			return fail("The AVR bootloader didn't report the CRC.");
		if ((uint16_t)(r.payload[0] | (r.payload[1] << 8)) != crc16(img, n))
			return fail("The AVR's flash doesn't match the image (CRC differs).");
		// RUN's reply can be lost after the application has started, and a retry then reaches the application
		// (BAD_CMD): so the answer that counts is the application's own PING
		bool refused = env.link(CMD_BOOT_RUN, nullptr, 0, &r) == proto::LINK_OK && r.status == proto::ST_BAD_ARG;
		if (refused) return fail("The AVR bootloader wouldn't start the new application.");
		env.sleep(300);
		for (int i = 0; i < 30; i++) {
			bool boot = true;
			if (in_bootloader(&boot)) {
				if (!boot) return true;
				env.link(CMD_BOOT_RUN, nullptr, 0, &r);   // still waiting: ask again
			}
			env.sleep(100);
		}
		return fail("The new AVR application didn't start.");
	}
};

}  // namespace

bool run(const uint8_t *img, size_t n, const Env &env, std::string *why) {
	if (!img || n == 0 || n > APP_MAX) {
		if (why) *why = "The AVR image is empty or too big.";
		return false;
	}
	Run r{img, n, env, why, {}};
	uint16_t crc = crc16(img, n);
	r.trailer[0] = (uint8_t)n;
	r.trailer[1] = (uint8_t)(n >> 8);
	r.trailer[2] = (uint8_t)crc;
	r.trailer[3] = (uint8_t)(crc >> 8);
	return r.enter() && r.info() && r.write() && r.check_and_run();
}

}  // namespace avrupd
