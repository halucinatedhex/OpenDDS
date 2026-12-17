#include <string.h>
#include <unity.h>
#include "proto.h"

using namespace proto;

void setUp() {}
void tearDown() {}

static void test_crc8_check_value() {
	TEST_ASSERT_EQUAL_HEX8(0xF4, crc8((const uint8_t *)"123456789", 9));
}

static void test_build_request_set_inc() {
	const uint8_t p[] = {0x78, 0x56, 0x34, 0x12};
	uint8_t out[MAX_FRAME];
	size_t n = build_request(CMD_SET_INC, p, 4, out);
	const uint8_t body[] = {0x02, 0x04, 0x78, 0x56, 0x34, 0x12};
	const uint8_t want[] = {0xA5, 0x02, 0x04, 0x78, 0x56, 0x34, 0x12, crc8(body, 6)};
	TEST_ASSERT_EQUAL(8, n);
	TEST_ASSERT_EQUAL_HEX8_ARRAY(want, out, 8);
}

static void test_build_request_too_long() {
	uint8_t p[66] = {0};
	uint8_t out[MAX_FRAME + 8];
	TEST_ASSERT_EQUAL(0, build_request(CMD_LOAD_TABLE, p, 66, out));
}

static void make_reply(uint8_t *buf, uint8_t status, const uint8_t *p, uint8_t len) {
	buf[0] = SYNC; buf[1] = status; buf[2] = len;
	memcpy(&buf[3], p, len);
	buf[3 + len] = crc8(&buf[1], len + 2u);
}

static void test_parse_reply_ok() {
	uint8_t buf[16];
	const uint8_t p[] = {1, 0, 1};
	make_reply(buf, ST_OK, p, 3);
	Reply r;
	TEST_ASSERT_EQUAL(REPLY_OK, parse_reply(buf, 7, &r));
	TEST_ASSERT_EQUAL(ST_OK, r.status);
	TEST_ASSERT_EQUAL(3, r.len);
	TEST_ASSERT_EQUAL_HEX8_ARRAY(p, r.payload, 3);
}

static void test_parse_reply_errors() {
	uint8_t buf[80];
	Reply r;
	make_reply(buf, ST_OK, nullptr, 0);
	buf[0] = 0x5A;
	TEST_ASSERT_EQUAL(REPLY_BAD_SYNC, parse_reply(buf, 4, &r));
	make_reply(buf, ST_OK, nullptr, 0);
	buf[2] = 66;                                         // len over 65
	TEST_ASSERT_EQUAL(REPLY_BAD_LEN, parse_reply(buf, 70, &r));
	make_reply(buf, ST_OK, nullptr, 0);
	TEST_ASSERT_EQUAL(REPLY_BAD_LEN, parse_reply(buf, 5, &r));   // size disagrees with len
	make_reply(buf, ST_OK, nullptr, 0);
	buf[3] ^= 0x01;
	TEST_ASSERT_EQUAL(REPLY_BAD_CRC, parse_reply(buf, 4, &r));
}

static void test_hex_decode() {
	uint8_t out[4];
	size_t n = 99;
	TEST_ASSERT_TRUE(hex_decode("a5FF", out, 4, &n));
	TEST_ASSERT_EQUAL(2, n);
	TEST_ASSERT_EQUAL_HEX8(0xA5, out[0]);
	TEST_ASSERT_EQUAL_HEX8(0xFF, out[1]);
	TEST_ASSERT_FALSE(hex_decode("0G", out, 4, &n));
	TEST_ASSERT_FALSE(hex_decode("ABC", out, 4, &n));
	TEST_ASSERT_FALSE(hex_decode("", out, 4, &n));
	TEST_ASSERT_FALSE(hex_decode("0102030405", out, 4, &n));   // more than max
}

static void test_hex_encode() {
	const uint8_t d[] = {0xA5, 0x0F};
	char out[5];
	hex_encode(d, 2, out);
	TEST_ASSERT_EQUAL_STRING("A50F", out);
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_crc8_check_value);
	RUN_TEST(test_build_request_set_inc);
	RUN_TEST(test_build_request_too_long);
	RUN_TEST(test_parse_reply_ok);
	RUN_TEST(test_parse_reply_errors);
	RUN_TEST(test_hex_decode);
	RUN_TEST(test_hex_encode);
	return UNITY_END();
}
