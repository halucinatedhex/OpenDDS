#include <string.h>
#include <unity.h>
#include <string>
#include <vector>
#include "avrupd.h"
#include "proto.h"

extern "C" {
#include "../../../avr-firmware/src/boot/bootproto.h"
}

// ---- a simulated ATmega16: the application (PING 0.1, ENTER_BOOT) or the real bootloader code ----
static uint8_t flash[16384];
static void f_write(uint16_t addr, const uint8_t *d) { memcpy(&flash[addr], d, BOOT_PAGE); }
static uint8_t f_read(uint16_t addr) { return flash[addr]; }
static const struct boot_flash FLASH = {f_write, f_read};
static struct boot_state bs;
static bool in_boot;
static bool has_bootloader;
static int calls, fail_on_call, fail_count, silent_from;
static uint8_t lose_reply_of;   // the bootloader acts on this command once, but its reply is lost
static uint8_t app_minor;

static void app_reply(uint8_t status, const uint8_t *p, uint8_t n, proto::Reply *r) {
	r->status = status;
	r->len = n;
	if (n) memcpy(r->payload, p, n);
}

static proto::LinkErr fake(uint8_t cmd, const uint8_t *payload, size_t n, proto::Reply *r) {
	calls++;
	if (silent_from && calls >= silent_from) return proto::LINK_NO_ACK;
	if (lose_reply_of && in_boot && cmd == lose_reply_of) {
		lose_reply_of = 0;
		uint8_t req[proto::MAX_FRAME], rep[80];
		size_t len = proto::build_request(cmd, payload, n, req);
		boot_handle(req, (uint8_t)len, rep, &bs, &FLASH);
		if (bs.run) {
			in_boot = false;
			bs.run = 0;
			app_minor = 2;
		}
		return proto::LINK_NO_REPLY;
	}
	if (fail_on_call && calls >= fail_on_call && fail_count > 0) {
		fail_count--;
		if (in_boot && cmd == CMD_BOOT_WRITE) {
			// the bootloader got the chunk, but its reply was lost: the retry must be harmless
			uint8_t req[proto::MAX_FRAME], rep[80];
			size_t len = proto::build_request(cmd, payload, n, req);
			boot_handle(req, (uint8_t)len, rep, &bs, &FLASH);
		}
		return proto::LINK_NO_REPLY;
	}
	if (!in_boot) {
		if (cmd == proto::CMD_PING) {
			uint8_t v[3] = {1, 0, app_minor};
			app_reply(0, v, 3, r);
			return proto::LINK_OK;
		}
		if (cmd == avrupd::CMD_ENTER_BOOT) {
			if (has_bootloader) {
				in_boot = true;
				boot_init(&bs);
			}
			app_reply(0, nullptr, 0, r);
			return proto::LINK_OK;
		}
		app_reply(proto::ST_BAD_CMD, nullptr, 0, r);
		return proto::LINK_OK;
	}
	uint8_t req[proto::MAX_FRAME], rep[80];
	size_t len = proto::build_request(cmd, payload, n, req);
	uint8_t rn = boot_handle(req, (uint8_t)len, rep, &bs, &FLASH);
	if (proto::parse_reply(rep, rn, r) != proto::REPLY_OK) return proto::LINK_BAD_REPLY;
	if (bs.run) {   // the application starts
		in_boot = false;
		bs.run = 0;
		app_minor = 2;
	}
	return proto::LINK_OK;
}

static avrupd::Env env() {
	avrupd::Env e;
	e.link = fake;
	e.sleep = [](uint32_t) {};
	return e;
}

static std::vector<uint8_t> image(size_t n) {
	std::vector<uint8_t> v(n);
	for (size_t i = 0; i < n; i++) v[i] = (uint8_t)(i * 7 + 3);
	return v;
}

void setUp() {
	memset(flash, 0xFF, sizeof flash);
	in_boot = false;
	has_bootloader = true;
	calls = fail_on_call = fail_count = silent_from = 0;
	lose_reply_of = 0;
	app_minor = 1;
	boot_init(&bs);
}
void tearDown() {}

static void test_crc() {
	TEST_ASSERT_EQUAL_HEX16(0x29B1, avrupd::crc16((const uint8_t *)"123456789", 9));
}

static void test_success() {
	auto img = image(4300);
	std::string why;
	TEST_ASSERT_TRUE_MESSAGE(avrupd::run(img.data(), img.size(), env(), &why), why.c_str());
	TEST_ASSERT_EQUAL_MEMORY(img.data(), flash, img.size());
	TEST_ASSERT_TRUE(boot_app_valid(&FLASH));
	TEST_ASSERT_FALSE(in_boot);
	TEST_ASSERT_EQUAL(2, app_minor);
}

static void test_image_touching_the_trailer_page() {
	auto img = image(avrupd::APP_MAX);   // uses chunk 222, in the trailer's page
	std::string why;
	TEST_ASSERT_TRUE_MESSAGE(avrupd::run(img.data(), img.size(), env(), &why), why.c_str());
	TEST_ASSERT_EQUAL_MEMORY(img.data(), flash, img.size());
	TEST_ASSERT_TRUE(boot_app_valid(&FLASH));
}

static void test_lost_replies_retried() {
	auto img = image(3000);
	fail_on_call = 12;   // a BOOT_WRITE whose reply is lost, twice
	fail_count = 2;
	std::string why;
	TEST_ASSERT_TRUE_MESSAGE(avrupd::run(img.data(), img.size(), env(), &why), why.c_str());
	TEST_ASSERT_EQUAL_MEMORY(img.data(), flash, img.size());
}

static void test_run_reply_lost() {
	auto img = image(3000);
	lose_reply_of = CMD_BOOT_RUN;   // (the AVR header's macro) the application started; the retry reaches the application
	std::string why;
	TEST_ASSERT_TRUE_MESSAGE(avrupd::run(img.data(), img.size(), env(), &why), why.c_str());
	TEST_ASSERT_FALSE(in_boot);
}

static void test_avr_goes_silent() {
	auto img = image(3000);
	silent_from = 20;
	std::string why;
	TEST_ASSERT_FALSE(avrupd::run(img.data(), img.size(), env(), &why));
	TEST_ASSERT_TRUE(why.size() > 0);
	TEST_ASSERT_FALSE(boot_app_valid(&FLASH));   // the trailer was erased first: the bootloader stays
}

static void test_no_bootloader() {
	has_bootloader = false;
	auto img = image(3000);
	std::string why;
	TEST_ASSERT_FALSE(avrupd::run(img.data(), img.size(), env(), &why));
	TEST_ASSERT_TRUE(why.find("bootloader") != std::string::npos);
}

static void test_already_in_bootloader() {
	in_boot = true;   // e.g. an earlier update was cut off
	auto img = image(3000);
	std::string why;
	TEST_ASSERT_TRUE_MESSAGE(avrupd::run(img.data(), img.size(), env(), &why), why.c_str());
}

static void test_too_big_refused_before_sending() {
	auto img = image(avrupd::APP_MAX + 1);
	std::string why;
	TEST_ASSERT_FALSE(avrupd::run(img.data(), img.size(), env(), &why));
	TEST_ASSERT_EQUAL(0, calls);
	TEST_ASSERT_FALSE(avrupd::run(img.data(), 0, env(), &why));
	TEST_ASSERT_EQUAL(0, calls);
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_crc);
	RUN_TEST(test_success);
	RUN_TEST(test_image_touching_the_trailer_page);
	RUN_TEST(test_lost_replies_retried);
	RUN_TEST(test_run_reply_lost);
	RUN_TEST(test_avr_goes_silent);
	RUN_TEST(test_no_bootloader);
	RUN_TEST(test_already_in_bootloader);
	RUN_TEST(test_too_big_refused_before_sending);
	return UNITY_END();
}
