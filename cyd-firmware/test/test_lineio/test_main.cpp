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
	feed(std::string(1025, 'A'));
	TEST_ASSERT_EQUAL(1, overflows);
	feed(std::string(500, 'B') + "\nFREQ?\n");
	TEST_ASSERT_EQUAL(1, overflows);
	TEST_ASSERT_EQUAL(1, lines.size());
	TEST_ASSERT_EQUAL_STRING("FREQ?", lines[0].c_str());
	feed(std::string(1024, 'C') + "\n");                    // exactly MAX is fine
	TEST_ASSERT_EQUAL(2, lines.size());
	TEST_ASSERT_EQUAL(1024, lines[1].size());
}

static void test_reset_drops_partial() {
	feed("PARTIAL");
	la->reset();
	feed("NEW\n");
	TEST_ASSERT_EQUAL_STRING("NEW", lines[0].c_str());
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_line_endings);
	RUN_TEST(test_telnet_iac_stripped);
	RUN_TEST(test_overflow);
	RUN_TEST(test_reset_drops_partial);
	return UNITY_END();
}
