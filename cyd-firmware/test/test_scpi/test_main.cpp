#include <unity.h>
#include "scpi.h"

using namespace scpi;

static Parser *p;
static double freq;
static int freq_calls;
static Ctx last;

void setUp() {
	p = new Parser();
	freq = 1000;
	freq_calls = 0;
	p->add("[SOURce:]FREQuency", [](Ctx &c) {
		last = c;
		if (c.query) { c.out = "1000"; return; }
		if (c.params.size() != 1) { c.err = -109; return; }
		freq = c.params[0].num;
		freq_calls++;
	});
	p->add("OUTPut[:STATe]", [](Ctx &c) { last = c; });
	p->add("[SOURce:]VOLTage[:AMPLitude]", [](Ctx &c) { last = c; });
	p->add("[SOURce:]VOLTage:OFFSet", [](Ctx &c) { last = c; c.out = "off"; });
	p->add("*IDN", [](Ctx &c) { c.out = "ID"; });
	p->add("SYSTem:ERRor[:NEXT]", [](Ctx &c) { c.out = p->pop_error(); });
	p->add("DATA:USER", [](Ctx &c) { last = c; });
}
void tearDown() { delete p; }

static void test_header_forms() {
	const char *lines[] = {"FREQ 1000", "freq 1000", "SOUR:FREQ 1000", "SOURCE:FREQUENCY 1000", ":FREQ 1000", "Source:Freq 1000"};
	for (const char *l : lines) {
		freq = 0;
		TEST_ASSERT_EQUAL_STRING("", p->execute(l).c_str());
		TEST_ASSERT_EQUAL_DOUBLE(1000, freq);
	}
	TEST_ASSERT_EQUAL(0, p->error_count());
	p->execute("FRE 1");
	p->execute("FREQUENCYX 1");
	p->execute("SOU:FREQ 1");
	TEST_ASSERT_EQUAL(3, p->error_count());
	TEST_ASSERT_EQUAL_STRING("-113,\"Undefined header\"", p->pop_error().c_str());
}

static void test_optional_tail_node_and_longer_pattern() {
	p->execute("VOLT 2");
	TEST_ASSERT_FALSE(last.query);
	TEST_ASSERT_EQUAL_STRING("off", p->execute("VOLT:OFFS?").c_str());
	p->execute("VOLT:AMPL 3");
	TEST_ASSERT_EQUAL_DOUBLE(3, last.params[0].num);
	p->execute("OUTP:STAT ON");
	TEST_ASSERT_EQUAL_STRING("ON", last.params[0].text.c_str());
	TEST_ASSERT_EQUAL(0, p->error_count());
}

static void test_queries_joined() {
	TEST_ASSERT_EQUAL_STRING("1000;1000", p->execute("FREQ?;FREQ?").c_str());
	TEST_ASSERT_TRUE(last.query);
	TEST_ASSERT_EQUAL_STRING("ID;1000", p->execute("*IDN?;:SOUR:FREQ?").c_str());
}

static void test_units() {
	p->execute("FREQ 1.5KHZ");
	TEST_ASSERT_EQUAL_DOUBLE(1500, freq);
	p->execute("FREQ 1.5 kHz");
	TEST_ASSERT_EQUAL_DOUBLE(1500, freq);
	p->execute("FREQ 2MHZ");
	TEST_ASSERT_EQUAL_DOUBLE(2e6, freq);
	p->execute("VOLT 500MV");
	TEST_ASSERT_EQUAL_DOUBLE(0.5, last.params[0].num);
	TEST_ASSERT_TRUE(last.params[0].has_unit);
	p->execute("FREQ 1e3");
	TEST_ASSERT_EQUAL_DOUBLE(1000, freq);
	p->execute("FREQ -2.5");
	TEST_ASSERT_EQUAL_DOUBLE(-2.5, freq);
	TEST_ASSERT_EQUAL(0, p->error_count());
	freq = 7;
	p->execute("FREQ 1QQ");
	TEST_ASSERT_EQUAL_DOUBLE(7, freq);
	TEST_ASSERT_EQUAL_STRING("-131,\"Invalid suffix\"", p->pop_error().c_str());
}

static void test_param_kinds() {
	p->execute("OUTP ON");
	TEST_ASSERT_EQUAL(Param::WORD, last.params[0].kind);
	TEST_ASSERT_EQUAL_STRING("ON", last.params[0].text.c_str());
	p->execute("OUTP max");
	TEST_ASSERT_EQUAL_STRING("MAX", last.params[0].text.c_str());
	p->execute("DATA:USER \"a b\",'c;d'");
	TEST_ASSERT_EQUAL(2, last.params.size());
	TEST_ASSERT_EQUAL(Param::STR, last.params[0].kind);
	TEST_ASSERT_EQUAL_STRING("a b", last.params[0].text.c_str());
	TEST_ASSERT_EQUAL_STRING("c;d", last.params[1].text.c_str());
	p->execute("DATA:USER #13a;c");
	TEST_ASSERT_EQUAL(Param::BLOCK, last.params[0].kind);
	TEST_ASSERT_EQUAL_STRING("a;c", last.params[0].text.c_str());
	p->execute("DATA:USER 1,2, 3");
	TEST_ASSERT_EQUAL(3, last.params.size());
	TEST_ASSERT_EQUAL_DOUBLE(3, last.params[2].num);
	TEST_ASSERT_EQUAL(0, p->error_count());
}

static void test_bad_syntax() {
	p->execute("DATA:USER \"unterminated");
	p->execute("DATA:USER #19ab");          // block shorter than declared
	p->execute("DATA:USER 1,,2");
	TEST_ASSERT_EQUAL(3, p->error_count());
	TEST_ASSERT_EQUAL_STRING("-102,\"Syntax error\"", p->pop_error().c_str());
}

static void test_first_error_skips_rest_of_line() {
	p->execute("FREQ 1;BOGUS;FREQ 2");
	TEST_ASSERT_EQUAL_DOUBLE(1, freq);
	TEST_ASSERT_EQUAL(1, freq_calls);
	TEST_ASSERT_EQUAL(1, p->error_count());
	p->execute("FREQ");                      // handler reports -109
	TEST_ASSERT_EQUAL(2, p->error_count());
	p->pop_error();
	TEST_ASSERT_EQUAL_STRING("-109,\"Missing parameter\"", p->pop_error().c_str());
	TEST_ASSERT_EQUAL_STRING("0,\"No error\"", p->pop_error().c_str());
}

static void test_queue_overflow() {
	for (int i = 0; i < 11; i++) p->execute("BOGUS");
	TEST_ASSERT_EQUAL(10, p->error_count());
	for (int i = 0; i < 9; i++) p->pop_error();
	TEST_ASSERT_EQUAL_STRING("-350,\"Queue overflow\"", p->pop_error().c_str());
}

static void test_error_query_through_parser_and_blank_lines() {
	p->execute("BOGUS");
	TEST_ASSERT_EQUAL_STRING("-113,\"Undefined header\"", p->execute("SYST:ERR?").c_str());
	TEST_ASSERT_EQUAL_STRING("0,\"No error\"", p->execute("SYSTEM:ERROR:NEXT?").c_str());
	TEST_ASSERT_EQUAL_STRING("", p->execute("").c_str());
	TEST_ASSERT_EQUAL_STRING("", p->execute("   ").c_str());
	TEST_ASSERT_EQUAL(0, p->error_count());
}

static void test_error_counter_and_last_error() {
	unsigned before = p->errors_pushed();
	p->execute("BOGUS");
	p->execute("FREQ");
	TEST_ASSERT_EQUAL(before + 2, p->errors_pushed());
	TEST_ASSERT_EQUAL(-109, p->last_error());
	for (int i = 0; i < 12; i++) p->execute("BOGUS");
	TEST_ASSERT_EQUAL(before + 14, p->errors_pushed());
	TEST_ASSERT_EQUAL(-113, p->last_error());
}

static void test_remote_flag_reaches_handlers() {
	scpi::Parser p;
	static int seen = -1;
	p.add("SYSTem:THING", [](scpi::Ctx &c) { seen = c.remote ? 1 : 0; });
	p.execute("SYST:THING");
	TEST_ASSERT_EQUAL(0, seen);   // USB, the default
	p.execute("SYST:THING", true);
	TEST_ASSERT_EQUAL(1, seen);
	p.execute("*CLS;SYST:THING", true);   // every command of a compound line
	TEST_ASSERT_EQUAL(1, seen);
	TEST_ASSERT_EQUAL_STRING("Command protected", scpi::error_text(-203));
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_remote_flag_reaches_handlers);
	RUN_TEST(test_header_forms);
	RUN_TEST(test_optional_tail_node_and_longer_pattern);
	RUN_TEST(test_queries_joined);
	RUN_TEST(test_units);
	RUN_TEST(test_param_kinds);
	RUN_TEST(test_bad_syntax);
	RUN_TEST(test_first_error_skips_rest_of_line);
	RUN_TEST(test_queue_overflow);
	RUN_TEST(test_error_query_through_parser_and_blank_lines);
	RUN_TEST(test_error_counter_and_last_error);
	return UNITY_END();
}
