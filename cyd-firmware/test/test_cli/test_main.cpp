#include <string.h>
#include <unity.h>
#include <vector>
#include "cli.h"

using namespace proto;

static int link_calls;
static std::vector<uint8_t> last_payload;
static uint8_t last_cmd;
static LinkErr next_err = LINK_OK;
static Reply next_reply;

static LinkErr fake(uint8_t cmd, const uint8_t *p, size_t n, Reply *r) {
	link_calls++;
	last_cmd = cmd;
	last_payload.assign(p, p + n);
	*r = next_reply;
	return next_err;
}

static Pots *pots;
static Cli *cli;

void setUp() {
	link_calls = 0;
	next_err = LINK_OK;
	next_reply = Reply{ST_OK, 0, {0}};
	pots = new Pots(fake);
	cli = new Cli(fake, *pots, [] { return 7u; });
}
void tearDown() { delete cli; delete pots; }

static void test_malformed_link_lines_send_nothing() {
	TEST_ASSERT_EQUAL_STRING("ERR BAD_HEX", cli->handle("LINK 0G").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR BAD_HEX", cli->handle("LINK ABC").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR BAD_HEX", cli->handle("LINK").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR BAD_HEX", cli->handle("LINK ").c_str());
	std::string big = "LINK " + std::string(2 * 67, 'A');   // 67 bytes: cmd + 66 payload
	TEST_ASSERT_EQUAL_STRING("ERR BAD_HEX", cli->handle(big).c_str());
	TEST_ASSERT_EQUAL(0, link_calls);
}

static void test_unknown_and_too_long() {
	TEST_ASSERT_EQUAL_STRING("ERR BAD_COMMAND", cli->handle("FOO").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR BAD_COMMAND", cli->handle("").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR TOO_LONG", cli->handle(std::string(301, 'P')).c_str());
	TEST_ASSERT_EQUAL(0, link_calls);
}

static void test_link_ok_with_payload() {
	next_reply = Reply{ST_OK, 3, {1, 0, 1}};
	TEST_ASSERT_EQUAL_STRING("OK 00 010001", cli->handle("LINK 01").c_str());
	TEST_ASSERT_EQUAL(CMD_PING, last_cmd);
	TEST_ASSERT_EQUAL(0, last_payload.size());
}

static void test_link_passes_payload_and_empty_reply() {
	TEST_ASSERT_EQUAL_STRING("OK 00 -", cli->handle("LINK 0278563412\r").c_str());
	TEST_ASSERT_EQUAL(CMD_SET_INC, last_cmd);
	TEST_ASSERT_EQUAL(4, last_payload.size());
	TEST_ASSERT_EQUAL_HEX8(0x12, last_payload[3]);
}

static void test_link_errors() {
	next_err = LINK_NO_ACK;
	TEST_ASSERT_EQUAL_STRING("ERR NO_ACK", cli->handle("LINK 01").c_str());
	next_err = LINK_NO_REPLY;
	TEST_ASSERT_EQUAL_STRING("ERR NO_REPLY", cli->handle("LINK 01").c_str());
	next_err = LINK_BAD_REPLY;
	TEST_ASSERT_EQUAL_STRING("ERR BAD_REPLY", cli->handle("LINK 01").c_str());
}

static void test_ping() {
	next_reply = Reply{ST_OK, 3, {1, 0, 1}};
	TEST_ASSERT_EQUAL_STRING("OK DDS proto=1 fw=0.1", cli->handle("PING").c_str());
	next_err = LINK_NO_ACK;
	TEST_ASSERT_EQUAL_STRING("ERR NO_ACK", cli->handle("PING").c_str());
}

static void test_pot_commands() {
	TEST_ASSERT_EQUAL_STRING("OK", cli->handle("POT A 40").c_str());
	TEST_ASSERT_EQUAL(40, pots->pos(Pots::AMPLITUDE));
	TEST_ASSERT_EQUAL_STRING("OK", cli->handle("POT O 3").c_str());
	TEST_ASSERT_EQUAL(3, pots->pos(Pots::OFFSET));
	int before = link_calls;
	TEST_ASSERT_EQUAL_STRING("ERR BAD_ARG", cli->handle("POT X 4").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR BAD_ARG", cli->handle("POT A 100").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR BAD_ARG", cli->handle("POT A 4x").c_str());
	TEST_ASSERT_EQUAL_STRING("ERR BAD_ARG", cli->handle("POT A").c_str());
	TEST_ASSERT_EQUAL(before, link_calls);
	next_err = LINK_NO_REPLY;
	TEST_ASSERT_EQUAL_STRING("ERR POT_FAILED", cli->handle("POT A 10").c_str());
	next_err = LINK_OK;
	TEST_ASSERT_EQUAL_STRING("OK", cli->handle("POTHOME").c_str());
	TEST_ASSERT_EQUAL(0, pots->pos(Pots::AMPLITUDE));
	TEST_ASSERT_EQUAL(0, pots->pos(Pots::OFFSET));
}

static void test_linkabort() {
	bool ack = true;
	int aborts = 0;
	Cli with_hook(fake, *pots, [] { return 7u; }, [&] { aborts++; return ack; });
	TEST_ASSERT_EQUAL_STRING("OK", with_hook.handle("LINKABORT").c_str());
	ack = false;
	TEST_ASSERT_EQUAL_STRING("ERR NO_ACK", with_hook.handle("LINKABORT").c_str());
	TEST_ASSERT_EQUAL(2, aborts);
	TEST_ASSERT_EQUAL(0, link_calls);
	TEST_ASSERT_EQUAL_STRING("ERR BAD_COMMAND", cli->handle("LINKABORT").c_str());   // no hook
}

static void test_info() {
	TEST_ASSERT_EQUAL_STRING("OK CYD-DDS 0.1 7", cli->handle("INFO").c_str());
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_malformed_link_lines_send_nothing);
	RUN_TEST(test_unknown_and_too_long);
	RUN_TEST(test_link_ok_with_payload);
	RUN_TEST(test_link_passes_payload_and_empty_reply);
	RUN_TEST(test_link_errors);
	RUN_TEST(test_ping);
	RUN_TEST(test_pot_commands);
	RUN_TEST(test_linkabort);
	RUN_TEST(test_info);
	return UNITY_END();
}
