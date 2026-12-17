#include <unity.h>
#include <vector>
#include "pots.h"

using namespace proto;

struct Call { uint8_t cmd; std::vector<uint8_t> payload; };
static std::vector<Call> calls;
static std::vector<LinkErr> script;   // results to return, in order; LINK_OK when exhausted

static LinkErr fake(uint8_t cmd, const uint8_t *p, size_t n, Reply *r) {
	calls.push_back({cmd, std::vector<uint8_t>(p, p + n)});
	LinkErr e = LINK_OK;
	if (!script.empty()) { e = script.front(); script.erase(script.begin()); }
	r->status = ST_OK;
	r->len = 0;
	return e;
}

void setUp() { calls.clear(); script.clear(); }
void tearDown() {}

static void assert_step(size_t i, uint8_t pot, uint8_t dir, uint8_t count) {
	TEST_ASSERT_TRUE(i < calls.size());
	TEST_ASSERT_EQUAL_HEX8(CMD_POT_STEP, calls[i].cmd);
	TEST_ASSERT_EQUAL(3, calls[i].payload.size());
	TEST_ASSERT_EQUAL(pot, calls[i].payload[0]);
	TEST_ASSERT_EQUAL(dir, calls[i].payload[1]);
	TEST_ASSERT_EQUAL(count, calls[i].payload[2]);
}

static void test_unknown_at_start() {
	Pots pots(fake);
	TEST_ASSERT_EQUAL(-1, pots.pos(Pots::AMPLITUDE));
	TEST_ASSERT_EQUAL(-1, pots.pos(Pots::OFFSET));
}

static void test_first_set_homes_then_steps_up() {
	Pots pots(fake);
	TEST_ASSERT_TRUE(pots.set(0, 40));
	TEST_ASSERT_EQUAL(2, calls.size());
	assert_step(0, 0, 0, 100);
	assert_step(1, 0, 1, 40);
	TEST_ASSERT_EQUAL(40, pots.pos(0));
}

static void test_known_position_steps_difference_only() {
	Pots pots(fake);
	pots.set(0, 40);
	calls.clear();
	TEST_ASSERT_TRUE(pots.set(0, 30));
	TEST_ASSERT_EQUAL(1, calls.size());
	assert_step(0, 0, 0, 10);
	calls.clear();
	TEST_ASSERT_TRUE(pots.set(0, 30));          // no move, nothing sent
	TEST_ASSERT_EQUAL(0, calls.size());
}

static void test_failed_step_makes_position_unknown_and_is_not_retried() {
	Pots pots(fake);
	pots.set(1, 50);
	calls.clear();
	script = {LINK_NO_REPLY};
	TEST_ASSERT_FALSE(pots.set(1, 60));
	TEST_ASSERT_EQUAL(1, calls.size());         // exactly one attempt
	TEST_ASSERT_EQUAL(-1, pots.pos(1));
	calls.clear();
	TEST_ASSERT_TRUE(pots.set(1, 5));           // re-homes first
	assert_step(0, 1, 0, 100);
	assert_step(1, 1, 1, 5);
	TEST_ASSERT_EQUAL(5, pots.pos(1));
}

static void test_bad_arguments_send_nothing() {
	Pots pots(fake);
	TEST_ASSERT_FALSE(pots.set(0, 100));
	TEST_ASSERT_FALSE(pots.set(0, -1));
	TEST_ASSERT_FALSE(pots.set(2, 10));
	TEST_ASSERT_EQUAL(0, calls.size());
}

static void test_home_sets_zero() {
	Pots pots(fake);
	TEST_ASSERT_TRUE(pots.home(1));
	assert_step(0, 1, 0, 100);
	TEST_ASSERT_EQUAL(0, pots.pos(1));
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_unknown_at_start);
	RUN_TEST(test_first_set_homes_then_steps_up);
	RUN_TEST(test_known_position_steps_difference_only);
	RUN_TEST(test_failed_step_makes_position_unknown_and_is_not_retried);
	RUN_TEST(test_bad_arguments_send_nothing);
	RUN_TEST(test_home_sets_zero);
	return UNITY_END();
}
