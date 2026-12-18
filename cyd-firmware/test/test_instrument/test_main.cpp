#include <math.h>
#include <map>
#include <unity.h>
#include <vector>
#include "instrument.h"

using namespace proto;

struct Frame { uint8_t cmd; std::vector<uint8_t> p; };
static std::vector<Frame> frames;
static int fail_at = -1;           // fail the Nth frame from now (0 = next)

static LinkErr fake(uint8_t cmd, const uint8_t *p, size_t n, Reply *r) {
	frames.push_back({cmd, std::vector<uint8_t>(p, p + n)});
	r->status = ST_OK;
	r->len = 0;
	if (fail_at == 0) { fail_at = -1; return LINK_NO_REPLY; }
	if (fail_at > 0) fail_at--;
	return LINK_OK;
}

struct MemStore : Store {
	std::map<int, std::pair<State, std::vector<uint8_t>>> m;
	bool load(int slot, State &s, uint8_t t[256]) override {
		auto it = m.find(slot);
		if (it == m.end()) return false;
		s = it->second.first;
		for (int i = 0; i < 256; i++) t[i] = it->second.second[i];
		return true;
	}
	bool save(int slot, const State &s, const uint8_t t[256]) override {
		m[slot] = {s, std::vector<uint8_t>(t, t + 256)};
		return true;
	}
};

static Pots *pots;
static MemStore *store;
static Instrument *inst;
static int changes;

void setUp() {
	frames.clear();
	fail_at = -1;
	pots = new Pots(fake);
	store = new MemStore();
	inst = new Instrument(fake, *pots, store);
	changes = 0;
	inst->on_change = [] { changes++; };
}
void tearDown() { delete inst; delete store; delete pots; }

static uint32_t inc_of(const Frame &f) { return f.p[0] | f.p[1] << 8 | f.p[2] << 16 | (uint32_t)f.p[3] << 24; }
static int count(uint8_t cmd) { int n = 0; for (auto &f : frames) n += f.cmd == cmd; return n; }

// POT_STEP frames as (pot, signed steps)
static std::vector<std::pair<int, int>> pot_moves() {
	std::vector<std::pair<int, int>> v;
	for (auto &f : frames)
		if (f.cmd == CMD_POT_STEP) v.push_back({f.p[0], f.p[1] ? f.p[2] : -f.p[2]});
	return v;
}

static void test_nominal_model() {
	TEST_ASSERT_EQUAL(0, nominal::amp_tap(0));
	TEST_ASSERT_DOUBLE_WITHIN(0.03, 1.0, nominal::gain(nominal::amp_tap(1.0)));
	TEST_ASSERT_DOUBLE_WITHIN(0.06, 2.0, nominal::gain(nominal::amp_tap(2.0)));
	TEST_ASSERT_DOUBLE_WITHIN(0.01, 50.0 / 15.0, nominal::gain(99));
	bool ok;
	TEST_ASSERT_EQUAL((int)lround(99 * 1.25 / 2.55), nominal::off_tap(0.4, 0, &ok));
	TEST_ASSERT_TRUE(ok);
	nominal::off_tap(0.4, 3.0, &ok);
	TEST_ASSERT_FALSE(ok);
	nominal::off_tap(0, 0, &ok);
	TEST_ASSERT_TRUE(ok);
	nominal::off_tap(0, 0.5, &ok);
	TEST_ASSERT_FALSE(ok);
	uint8_t cs; uint16_t ocr;
	TEST_ASSERT_TRUE(nominal::hs_settings(1000, &cs, &ocr));
	TEST_ASSERT_EQUAL(1, cs); TEST_ASSERT_EQUAL(7999, ocr);
	TEST_ASSERT_TRUE(nominal::hs_settings(100, &cs, &ocr));
	TEST_ASSERT_EQUAL(2, cs); TEST_ASSERT_EQUAL(9999, ocr);
	TEST_ASSERT_FALSE(nominal::hs_settings(8e6 + 1, &cs, &ocr));
	TEST_ASSERT_FALSE(nominal::hs_settings(0.1, &cs, &ocr));
}

static void test_begin_homes_amplitude_first_then_offset() {
	TEST_ASSERT_EQUAL(0, inst->begin());
	auto mv = pot_moves();
	TEST_ASSERT_TRUE(mv.size() >= 2);
	TEST_ASSERT_EQUAL(0, mv[0].first);
	TEST_ASSERT_EQUAL(-100, mv[0].second);
	TEST_ASSERT_EQUAL(1, mv[1].first);
	TEST_ASSERT_EQUAL(-100, mv[1].second);
	TEST_ASSERT_TRUE(count(CMD_STOP) >= 1);            // the AVR starts idle; begin() keeps it stopped
	TEST_ASSERT_FALSE(inst->state().output);
}

static void test_freq() {
	inst->begin(); frames.clear(); changes = 0;
	TEST_ASSERT_EQUAL(0, inst->set_freq(1000));
	TEST_ASSERT_EQUAL(1, frames.size());
	TEST_ASSERT_EQUAL(CMD_SET_INC, frames[0].cmd);
	TEST_ASSERT_EQUAL_UINT32((uint32_t)llround(1000.0 * 10 * 4294967296.0 / 16e6), inc_of(frames[0]));
	TEST_ASSERT_EQUAL(1, changes);
	frames.clear();
	TEST_ASSERT_EQUAL(-222, inst->set_freq(0));
	TEST_ASSERT_EQUAL(-222, inst->set_freq(250001));
	TEST_ASSERT_EQUAL(0, frames.size());
	TEST_ASSERT_EQUAL(1, changes);
	inst->set_sync(true); frames.clear();
	inst->set_freq(1000);
	TEST_ASSERT_EQUAL_UINT32((uint32_t)llround(1000.0 * 15 * 4294967296.0 / 16e6), inc_of(frames[0]));
	TEST_ASSERT_EQUAL_UINT32(1, nominal::phase_inc(0.0001, false));   // never 0
}

static void test_wave_and_user_table() {
	inst->begin(); frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_wave(Wave::TRI));
	TEST_ASSERT_EQUAL(CMD_SEL_WAVE, frames[0].cmd);
	TEST_ASSERT_EQUAL(2, frames[0].p[0]);
	uint8_t t[256];
	for (int i = 0; i < 256; i++) t[i] = (uint8_t)(255 - i);
	frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_user(t));
	TEST_ASSERT_EQUAL(0, frames.size());              // not the active wave yet
	TEST_ASSERT_EQUAL(0, inst->set_wave(Wave::USER));
	TEST_ASSERT_EQUAL(4, frames.size());
	for (int k = 0; k < 4; k++) {
		TEST_ASSERT_EQUAL(CMD_LOAD_TABLE, frames[k].cmd);
		TEST_ASSERT_EQUAL(65, frames[k].p.size());
		TEST_ASSERT_EQUAL(k * 64, frames[k].p[0]);
		TEST_ASSERT_EQUAL(255 - k * 64, frames[k].p[1]);
	}
	frames.clear();
	t[0] = 7;
	inst->set_user(t);                                // active: reloads
	TEST_ASSERT_EQUAL(4, frames.size());
}

static void test_levels_safety_order() {
	inst->begin();
	TEST_ASSERT_EQUAL(0, inst->set_levels(4, 0));      // G 0.8
	int p_hi = inst->amp_pos(), q_hi = inst->off_pos();
	TEST_ASSERT_EQUAL(nominal::amp_tap(0.8), p_hi);
	frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_levels(1, 0.3));    // lower gain: amplitude moves first
	auto mv = pot_moves();
	TEST_ASSERT_EQUAL(2, mv.size());
	TEST_ASSERT_EQUAL(0, mv[0].first);
	TEST_ASSERT_TRUE(mv[0].second < 0);
	TEST_ASSERT_EQUAL(1, mv[1].first);
	frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_levels(4, 0));      // higher gain: offset first, amplitude last
	mv = pot_moves();
	TEST_ASSERT_EQUAL(2, mv.size());
	TEST_ASSERT_EQUAL(1, mv[0].first);
	TEST_ASSERT_EQUAL(0, mv[1].first);
	TEST_ASSERT_TRUE(mv[1].second > 0);
	TEST_ASSERT_EQUAL(p_hi, inst->amp_pos());
	TEST_ASSERT_EQUAL(q_hi, inst->off_pos());
}

static void test_levels_limits() {
	inst->begin(); frames.clear(); changes = 0;
	TEST_ASSERT_EQUAL(-222, inst->set_levels(8, 2));   // 2 + 4 > 5
	TEST_ASSERT_EQUAL(-222, inst->set_vpp(11));
	TEST_ASSERT_EQUAL(-222, inst->set_vpp(-1));
	TEST_ASSERT_EQUAL(-222, inst->set_levels(0.5, 2)); // offset unreachable at G 0.1
	TEST_ASSERT_EQUAL(0, frames.size());
	TEST_ASSERT_EQUAL(0, changes);
	TEST_ASSERT_EQUAL(0, inst->set_levels(8, 1));      // 1 + 4 = 5: allowed
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, 8, inst->state().vpp);
}

static void test_link_failure_mid_change() {
	inst->begin();
	inst->set_levels(4, 0);
	State before = inst->state();
	frames.clear();
	fail_at = 0;                                       // the first POT_STEP fails
	TEST_ASSERT_EQUAL(-240, inst->set_levels(1, 0.3));
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, before.vpp, inst->state().vpp);
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, before.offset, inst->state().offset);
	TEST_ASSERT_EQUAL(-1, inst->amp_pos());
	frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_levels(1, 0.3));
	auto mv = pot_moves();
	TEST_ASSERT_EQUAL(0, mv[0].first);                 // re-homes amplitude first
	TEST_ASSERT_EQUAL(-100, mv[0].second);
}

static void test_offset_failure_rehomes_amplitude_first() {
	inst->begin();
	inst->set_levels(4, 0);
	frames.clear();
	fail_at = 1;                                       // amp move ok, offset move fails
	TEST_ASSERT_EQUAL(-240, inst->set_levels(2, 0.5));
	TEST_ASSERT_EQUAL(-1, inst->off_pos());
	frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_levels(2, 0.5));
	auto mv = pot_moves();
	TEST_ASSERT_EQUAL(0, mv[0].first);                 // amplitude homes before the unknown offset moves
	TEST_ASSERT_EQUAL(-100, mv[0].second);
}

static void test_output_sync_hs() {
	inst->begin(); frames.clear();
	inst->set_output(true);
	TEST_ASSERT_EQUAL(CMD_RUN, frames.back().cmd);
	TEST_ASSERT_EQUAL(0, frames.back().p[0]);
	inst->set_output(false);
	TEST_ASSERT_EQUAL(CMD_STOP, frames.back().cmd);
	TEST_ASSERT_EQUAL(128, frames.back().p[0]);
	inst->set_output(true);
	frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_sync(true));
	TEST_ASSERT_TRUE(count(CMD_SET_HS) >= 1);
	TEST_ASSERT_EQUAL(CMD_RUN, frames.back().cmd);
	TEST_ASSERT_EQUAL(1, frames.back().p[0]);
	frames.clear();
	TEST_ASSERT_EQUAL(0, inst->set_hs(true));          // turns sync off, re-runs mode 0
	TEST_ASSERT_FALSE(inst->state().sync);
	TEST_ASSERT_TRUE(inst->state().hs);
	bool saw_run0 = false;
	for (auto &f : frames) saw_run0 |= f.cmd == CMD_RUN && f.p[0] == 0;
	TEST_ASSERT_TRUE(saw_run0);
	TEST_ASSERT_EQUAL(CMD_SET_HS, frames.back().cmd);
	TEST_ASSERT_EQUAL(1, frames.back().p[0]);          // 1 kHz: cs 1
	TEST_ASSERT_EQUAL(0, inst->set_sync(true));
	TEST_ASSERT_FALSE(inst->state().hs);
	TEST_ASSERT_EQUAL(-222, inst->set_hs_freq(9e6));
}

static void test_sweep() {
	inst->begin();
	TEST_ASSERT_EQUAL(-222, inst->set_sweep_params(0, 1000, 1, false));
	TEST_ASSERT_EQUAL(-222, inst->set_sweep_params(100, 1000, 0, false));
	TEST_ASSERT_EQUAL(0, inst->set_sweep_params(100, 1000, 1, false));
	TEST_ASSERT_EQUAL(0, inst->set_sweep(true));
	frames.clear();
	inst->tick(0);
	TEST_ASSERT_EQUAL(1, frames.size());
	TEST_ASSERT_DOUBLE_WITHIN(0.01, 100, inc_of(frames[0]) * 16e6 / (10 * 4294967296.0));
	inst->tick(10);
	TEST_ASSERT_EQUAL(1, frames.size());               // closer than 20 ms
	inst->tick(500);
	TEST_ASSERT_EQUAL(2, frames.size());
	TEST_ASSERT_DOUBLE_WITHIN(0.5, 550, inc_of(frames[1]) * 16e6 / (10 * 4294967296.0));
	TEST_ASSERT_EQUAL(0, inst->set_freq(2000));        // stored, not sent
	TEST_ASSERT_EQUAL(2, frames.size());
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2000, inst->state().freq);
	inst->tick(1250);                                  // wraps: 0.25 s into the next sweep
	TEST_ASSERT_DOUBLE_WITHIN(0.5, 325, inc_of(frames.back()) * 16e6 / (10 * 4294967296.0));
	TEST_ASSERT_EQUAL(0, inst->set_sweep(false));
	TEST_ASSERT_DOUBLE_WITHIN(0.5, 2000, inc_of(frames.back()) * 16e6 / (10 * 4294967296.0));
	inst->set_sweep_params(100, 10000, 1, true);
	inst->set_sweep(true);
	frames.clear();
	inst->tick(5000);
	inst->tick(5500);                                  // log: halfway = 1000 Hz
	TEST_ASSERT_DOUBLE_WITHIN(1, 1000, inc_of(frames.back()) * 16e6 / (10 * 4294967296.0));
}

static void test_presets_and_reset() {
	inst->begin();
	inst->set_freq(1234);
	inst->set_wave(Wave::SQU);
	inst->set_levels(2, 0.5);
	TEST_ASSERT_EQUAL(0, inst->save(3));
	inst->reset();
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, 1000, inst->state().freq);
	TEST_ASSERT_TRUE(inst->state().wave == Wave::SIN);
	TEST_ASSERT_FALSE(inst->state().output);
	frames.clear(); changes = 0;
	TEST_ASSERT_EQUAL(0, inst->recall(3));
	TEST_ASSERT_EQUAL(1, changes);
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, 1234, inst->state().freq);
	TEST_ASSERT_TRUE(inst->state().wave == Wave::SQU);
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, 0.5, inst->state().offset);
	TEST_ASSERT_EQUAL(-224, inst->recall(4));
	TEST_ASSERT_EQUAL(-224, inst->save(10));
	TEST_ASSERT_EQUAL(-224, inst->recall(-1));
}

static void test_peek_reads_a_preset_without_touching_the_link() {
	inst->begin();
	inst->set_freq(777);
	inst->save(2);
	frames.clear();
	State s;
	TEST_ASSERT_TRUE(inst->peek(2, s));
	TEST_ASSERT_DOUBLE_WITHIN(1e-9, 777, s.freq);
	TEST_ASSERT_EQUAL(0, frames.size());
	TEST_ASSERT_FALSE(inst->peek(5, s));
	TEST_ASSERT_FALSE(inst->peek(10, s));
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_nominal_model);
	RUN_TEST(test_begin_homes_amplitude_first_then_offset);
	RUN_TEST(test_freq);
	RUN_TEST(test_wave_and_user_table);
	RUN_TEST(test_levels_safety_order);
	RUN_TEST(test_levels_limits);
	RUN_TEST(test_link_failure_mid_change);
	RUN_TEST(test_offset_failure_rehomes_amplitude_first);
	RUN_TEST(test_output_sync_hs);
	RUN_TEST(test_sweep);
	RUN_TEST(test_presets_and_reset);
	RUN_TEST(test_peek_reads_a_preset_without_touching_the_link);
	return UNITY_END();
}
