#include <string.h>
#include <unity.h>
#include <string>
#include <vector>
#include "lineio.h"

static std::vector<std::string> lines;
static int overflows;
static LineAssembler *la;

void setUp() { lines.clear(); overflows = 0; la = new LineAssembler(); }
void tearDown() { delete la; }

static void feed(const std::string &s) {
	la->feed((const uint8_t *)s.data(), s.size(), [](const std::string &l) { lines.push_back(l); }, [] { overflows++; });
}

static void test_line_endings() {
	feed("A\r\nB\nC");
	TEST_ASSERT_EQUAL(2, lines.size());
	TEST_ASSERT_EQUAL_STRING("A", lines[0].c_str());
	TEST_ASSERT_EQUAL_STRING("B", lines[1].c_str());
	feed("D\n");
	TEST_ASSERT_EQUAL_STRING("CD", lines[2].c_str());
}

static void test_telnet_iac_stripped() {
	feed(std::string("\xFF\xFB\x01*IDN?\xFF\xFD\x03\n", 12));
	TEST_ASSERT_EQUAL(1, lines.size());
	TEST_ASSERT_EQUAL_STRING("*IDN?", lines[0].c_str());
	feed(std::string("\xFF\xFA\x18\x01\xFF\xF0X\n", 8));   // subnegotiation skipped
	TEST_ASSERT_EQUAL(2, lines.size());
	TEST_ASSERT_EQUAL_STRING("X", lines[1].c_str());
}

static void test_overflow() {
	TEST_ASSERT_TRUE(LineAssembler::MAX >= 1100);              // a 256-value CSV DATA:USER line fits
	feed(std::string(LineAssembler::MAX + 1, 'A'));
	TEST_ASSERT_EQUAL(1, overflows);
	feed(std::string(500, 'B') + "\nFREQ?\n");
	TEST_ASSERT_EQUAL(1, overflows);
	TEST_ASSERT_EQUAL(1, lines.size());
	TEST_ASSERT_EQUAL_STRING("FREQ?", lines[0].c_str());
	feed(std::string(LineAssembler::MAX, 'C') + "\n");      // exactly MAX is fine
	TEST_ASSERT_EQUAL(2, lines.size());
	TEST_ASSERT_EQUAL(LineAssembler::MAX, lines[1].size());
}

static void test_reset_drops_partial() {
	feed("PARTIAL");
	la->reset();
	feed("NEW\n");
	TEST_ASSERT_EQUAL_STRING("NEW", lines[0].c_str());
}

static void test_block_bytes_pass_through() {
	std::string blk = std::string("DATA:USER #15") + std::string("\n\r\xFF\xFB#", 5) + ";FREQ?\n";
	feed(blk);
	TEST_ASSERT_EQUAL(1, lines.size());
	TEST_ASSERT_EQUAL_STRING_LEN("DATA:USER #15\n\r\xFF\xFB#;FREQ?", lines[0].data(), lines[0].size());
	TEST_ASSERT_EQUAL(13 + 5 + 6, lines[0].size());
	feed("X \"#9\" #Z\n");                                // '#' in a string or not followed by a digit: plain text
	TEST_ASSERT_EQUAL_STRING("X \"#9\" #Z", lines[1].c_str());
	feed(std::string("#3256") + std::string(256, '\n') + "\n");   // block split across feeds still works
	TEST_ASSERT_EQUAL(3, lines.size());
	TEST_ASSERT_EQUAL(5 + 256, lines[2].size());
}

static void test_huge_block_length_does_not_swallow_later_lines() {
	feed("DATA:USER #9999999999\nFREQ?\n");                 // declared length beyond MAX: not a block
	TEST_ASSERT_EQUAL(2, lines.size());
	TEST_ASSERT_EQUAL_STRING("FREQ?", lines[1].c_str());
	feed("DATA:USER #42000" + std::string(LineAssembler::MAX + 10, 'x') + "\nFREQ?\n");   // overflows inside a block
	TEST_ASSERT_EQUAL(1, overflows);
	TEST_ASSERT_EQUAL(3, lines.size());
	TEST_ASSERT_EQUAL_STRING("FREQ?", lines[2].c_str());
}

static void test_http_request_lines_recognised() {
	// a web page can fetch() port 5025; the request line comes first, so the connection can be dropped
	// before the body's lines run as SCPI
	TEST_ASSERT_TRUE(is_http_request_line("POST / HTTP/1.1"));
	TEST_ASSERT_TRUE(is_http_request_line("GET /x?y HTTP/1.0\r"));
	TEST_ASSERT_TRUE(is_http_request_line("OPTIONS * HTTP/1.1"));
	TEST_ASSERT_TRUE(is_http_request_line("PUT /a HTTP/2"));
	TEST_ASSERT_FALSE(is_http_request_line("*IDN?"));
	TEST_ASSERT_FALSE(is_http_request_line("FREQ 1000"));
	TEST_ASSERT_FALSE(is_http_request_line("GET"));
	TEST_ASSERT_FALSE(is_http_request_line("SYST:COMM:LAN:SSID \"GET / HTTP/1.1\",\"x\""));
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_line_endings);
	RUN_TEST(test_telnet_iac_stripped);
	RUN_TEST(test_overflow);
	RUN_TEST(test_reset_drops_partial);
	RUN_TEST(test_http_request_lines_recognised);
	RUN_TEST(test_block_bytes_pass_through);
	RUN_TEST(test_huge_block_length_does_not_swallow_later_lines);
	return UNITY_END();
}
