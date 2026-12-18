#include <unity.h>
#include <string>
#include <vector>
#include "webapi.h"

using namespace webapi;

static scpi::Parser *p;

void setUp() {
	p = new scpi::Parser();
	p->add("FREQuency", [](scpi::Ctx &c) {
		if (c.query) c.out = "1000";
		else if (c.params.size() != 1) c.err = -109;
	});
	p->add("NAME", [](scpi::Ctx &c) { c.out = "a\"b\\c"; });
	p->add("WHERE", [](scpi::Ctx &c) { c.out = c.remote ? "remote" : "usb"; });
}
void tearDown() { delete p; }

static bool has(const std::string &s, const char *sub) { return s.find(sub) != std::string::npos; }

static void test_escape() {
	TEST_ASSERT_EQUAL_STRING("a\\\"b\\\\c\\nd\\u0001", json_escape(std::string("a\"b\\c\nd\x01")).c_str());
	TEST_ASSERT_EQUAL_STRING("plain", json_escape("plain").c_str());
}

static void test_state_json() {
	State s;
	s.freq = 1000;
	s.output = true;
	std::string j = state_json(s);
	TEST_ASSERT_TRUE(has(j, "\"t\":\"state\""));
	TEST_ASSERT_TRUE(has(j, "\"freq\":1000"));
	TEST_ASSERT_TRUE(has(j, "\"wave\":\"SIN\""));
	TEST_ASSERT_TRUE(has(j, "\"output\":true"));
	TEST_ASSERT_TRUE(has(j, "\"sw_log\":false"));
	std::string i = info_json("0.5.0", "0.1", "BENCH", "NOMINAL", "1.2.3.4", "CONNECTED x\"y", true);
	TEST_ASSERT_TRUE(has(i, "\"t\":\"info\""));
	TEST_ASSERT_TRUE(has(i, "\"net\":\"CONNECTED x\\\"y\""));
	TEST_ASSERT_TRUE(has(i, "\"pw\":true"));
}

static void test_handle_query_and_error() {
	std::string r = handle("{\"id\":7,\"cmd\":\"FREQ?\"}", *p);
	TEST_ASSERT_TRUE(has(r, "\"id\":7"));
	TEST_ASSERT_TRUE(has(r, "\"r\":\"1000\""));
	TEST_ASSERT_TRUE(has(r, "\"e\":0"));
	r = handle("{\"cmd\":\"FREQ\", \"id\": 8}", *p);
	TEST_ASSERT_TRUE(has(r, "\"id\":8"));
	TEST_ASSERT_TRUE(has(r, "\"e\":-109"));
	TEST_ASSERT_TRUE(has(r, "\"m\":\"Missing parameter\""));
	r = handle("{\"id\":9,\"cmd\":\"NAME?\"}", *p);
	TEST_ASSERT_TRUE(has(r, "\"r\":\"a\\\"b\\\\c\""));
	r = handle("{\"id\":11,\"cmd\":\"WHERE?\"}", *p);   // the page's commands count as remote
	TEST_ASSERT_TRUE(has(r, "\"r\":\"remote\""));
	r = handle("{\"id\":10,\"cmd\":\"FREQ \\\"x\\\\y\\\"\"}", *p);   // escaped quotes inside cmd parse
	TEST_ASSERT_TRUE(has(r, "\"id\":10"));
}

static void test_handle_bad_messages() {
	std::string r = handle("not json", *p);
	TEST_ASSERT_TRUE(has(r, "\"e\":-102"));
	r = handle("{\"id\":3}", *p);
	TEST_ASSERT_TRUE(has(r, "\"id\":3"));
	TEST_ASSERT_TRUE(has(r, "\"e\":-109"));
	r = handle("{\"id\":4,\"cmd\":\"FREQ 1\\nFREQ 2\"}", *p);   // a newline would smuggle a second line
	TEST_ASSERT_TRUE(has(r, "\"e\":-102"));
	std::string big(MAX_CMD + 1, 'A');
	r = handle("{\"id\":5,\"cmd\":\"" + big + "\"}", *p);
	TEST_ASSERT_TRUE(has(r, "\"e\":-102"));
	r = handle("{\"id\":99999999999999,\"cmd\":\"FREQ?\"}", *p);
	TEST_ASSERT_TRUE(has(r, "\"id\":0"));
	r = handle("{\"id\":6,\"cmd\":12}", *p);
	TEST_ASSERT_TRUE(has(r, "\"e\":-109"));
	r = handle("", *p);
	TEST_ASSERT_TRUE(has(r, "\"e\":-102"));
}

static void test_error_reported_without_stealing_older_errors() {
	p->execute("BOGUS");                       // another client's error, still queued
	std::string r = handle("{\"id\":1,\"cmd\":\"FREQ\"}", *p);
	TEST_ASSERT_TRUE(has(r, "\"e\":-109"));
	TEST_ASSERT_EQUAL(2, p->error_count());
	TEST_ASSERT_EQUAL_STRING("-113,\"Undefined header\"", p->pop_error().c_str());
}

static void test_escape_always_gives_valid_utf8() {
	// browsers close a WebSocket on a text frame that isn't UTF-8; an SSID or reply can hold any bytes
	TEST_ASSERT_EQUAL_STRING("caf\xc3\xa9", json_escape("caf\xc3\xa9").c_str());          // valid: unchanged
	TEST_ASSERT_EQUAL_STRING("\xe2\x82\xac", json_escape("\xe2\x82\xac").c_str());      // euro sign
	TEST_ASSERT_EQUAL_STRING("a\\ufffd b", json_escape("a\xff b").c_str());
	TEST_ASSERT_EQUAL_STRING("x\\ufffd", json_escape("x\xc3").c_str());                  // truncated at the end
	TEST_ASSERT_EQUAL_STRING("\\ufffd\\ufffd", json_escape("\xc0\x80").c_str());       // overlong NUL
	TEST_ASSERT_EQUAL_STRING("\\ufffd\\ufffd\\ufffd", json_escape("\xed\xa0\x80").c_str());   // surrogate
	TEST_ASSERT_EQUAL_STRING("\\ufffdA", json_escape("\xe2\x82" "A").c_str());           // cut short by ASCII
}

static void test_origin() {
	std::vector<std::string> hosts = {"cyd-dds.local", "192.168.1.50", "192.168.4.1"};
	TEST_ASSERT_TRUE(origin_ok("http://cyd-dds.local", hosts));
	TEST_ASSERT_TRUE(origin_ok("http://CYD-DDS.local", hosts));
	TEST_ASSERT_TRUE(origin_ok("http://192.168.1.50", hosts));
	TEST_ASSERT_TRUE(origin_ok("http://192.168.4.1:80", hosts));
	TEST_ASSERT_FALSE(origin_ok("https://evil.example", hosts));
	TEST_ASSERT_FALSE(origin_ok("http://cyd-dds.local.evil.example", hosts));
	TEST_ASSERT_FALSE(origin_ok("http://192.168.1.5", hosts));
	TEST_ASSERT_FALSE(origin_ok("null", hosts));
	TEST_ASSERT_FALSE(origin_ok("", hosts));
}

static void test_token() {
	TEST_ASSERT_TRUE(token_ok("/", ""));
	TEST_ASSERT_TRUE(token_ok("/?t=abc", "abc"));
	TEST_ASSERT_TRUE(token_ok("/?x=1&t=abc", "abc"));
	TEST_ASSERT_FALSE(token_ok("/", "abc"));
	TEST_ASSERT_FALSE(token_ok("/?t=abcd", "abc"));
	TEST_ASSERT_FALSE(token_ok("/?t=ab", "abc"));
	TEST_ASSERT_FALSE(token_ok("/?tt=abc", "abc"));
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_escape);
	RUN_TEST(test_state_json);
	RUN_TEST(test_handle_query_and_error);
	RUN_TEST(test_handle_bad_messages);
	RUN_TEST(test_error_reported_without_stealing_older_errors);
	RUN_TEST(test_token);
	RUN_TEST(test_escape_always_gives_valid_utf8);
	RUN_TEST(test_origin);
	return UNITY_END();
}
