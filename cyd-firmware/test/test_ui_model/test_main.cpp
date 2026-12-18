#include <string.h>
#include <unity.h>
#include <set>
#include <string>
#include "format.h"
#include "keyentry.h"
#include "themes.h"
#include "touchcal.h"

void setUp() {}
void tearDown() {}

static void test_themes() {
	TEST_ASSERT_EQUAL(7, THEME_COUNT);
	TEST_ASSERT_EQUAL_STRING("BENCH", THEMES[0].name);
	TEST_ASSERT_EQUAL_HEX32(0x38bdf8, THEMES[0].accent);
	TEST_ASSERT_EQUAL_HEX32(0x0a0c0f, THEMES[0].bg);
	TEST_ASSERT_EQUAL(2, theme_index("synth"));
	TEST_ASSERT_EQUAL(0, theme_index("Bench"));
	TEST_ASSERT_EQUAL(-1, theme_index("x"));
	std::set<std::string> names;
	for (auto &t : THEMES) names.insert(t.name);
	TEST_ASSERT_EQUAL(7, names.size());
}

static void check(const Reading &r, const char *v, const char *u) {
	TEST_ASSERT_EQUAL_STRING(v, r.value.c_str());
	TEST_ASSERT_EQUAL_STRING(u, r.unit.c_str());
}

static void test_formats() {
	check(format_freq(1000), "1.000000", "kHz");
	check(format_freq(250000), "250.0000", "kHz");
	check(format_freq(999.5), "999.5000", "Hz");
	check(format_freq(0.01), "0.010000", "Hz");
	check(format_freq(12345.678), "12.34568", "kHz");
	check(format_freq(1), "1.000000", "Hz");
	check(format_freq(999.99999), "1.000000", "kHz");     // rounding carries into the next unit
	check(format_offset(-0.5), "-0.500", "V");
	check(format_offset(0.25), "+0.250", "V");
	check(format_vpp(2), "2.000", "Vpp");
	check(format_seconds(1.5), "1.50", "s");
	check(format_seconds(120), "120", "s");
}

static void test_keyentry_basic() {
	KeyEntry k(0.01, 250000, false);
	k.range_label = "0.01 Hz - 250 kHz";
	TEST_ASSERT_EQUAL_STRING("0", k.text().c_str());
	for (char c : std::string("1.5")) k.press(c);
	TEST_ASSERT_EQUAL_STRING("1.5", k.text().c_str());
	double v;
	std::string err;
	TEST_ASSERT_TRUE(k.value(1000, &v, &err));
	TEST_ASSERT_EQUAL_DOUBLE(1500, v);
	k.press('.');
	TEST_ASSERT_EQUAL_STRING("1.5", k.text().c_str());   // second dot ignored
	k.press('-');
	TEST_ASSERT_EQUAL_STRING("1.5", k.text().c_str());   // no negatives here
	k.press('<'); k.press('<'); k.press('<');
	TEST_ASSERT_EQUAL_STRING("0", k.text().c_str());
	TEST_ASSERT_FALSE(k.value(1, &v, &err));
	TEST_ASSERT_EQUAL_STRING("Enter a value", err.c_str());
	k.press('.');
	TEST_ASSERT_EQUAL_STRING("0.", k.text().c_str());
	k.press('x');
	TEST_ASSERT_EQUAL_STRING("0.", k.text().c_str());
}

static void test_keyentry_limits() {
	KeyEntry k(0.01, 250000, false);
	k.range_label = "0.01 Hz - 250 kHz";
	for (char c : std::string("250000.01")) k.press(c);
	double v;
	std::string err;
	TEST_ASSERT_FALSE(k.value(1, &v, &err));
	TEST_ASSERT_TRUE(err.find("0.01 Hz - 250 kHz") != std::string::npos);
	KeyEntry s(0.01, 250000, false);
	for (char c : std::string("0.009")) s.press(c);
	TEST_ASSERT_FALSE(s.value(1, &v, &err));
	KeyEntry m(0.01, 250000, false);
	for (char c : std::string("12345678901")) m.press(c);
	TEST_ASSERT_EQUAL(10, m.text().size());
}

static void test_keyentry_negative() {
	KeyEntry k(-5, 5, true);
	k.press('-');
	TEST_ASSERT_EQUAL_STRING("-0", k.text().c_str());
	k.press('2'); k.press('.'); k.press('5');
	TEST_ASSERT_EQUAL_STRING("-2.5", k.text().c_str());
	double v;
	std::string err;
	TEST_ASSERT_TRUE(k.value(1, &v, &err));
	TEST_ASSERT_EQUAL_DOUBLE(-2.5, v);
	TEST_ASSERT_TRUE(k.value(0.001, &v, &err));            // mV
	TEST_ASSERT_EQUAL_DOUBLE(-0.0025, v);
	k.press('-');
	TEST_ASSERT_EQUAL_STRING("2.5", k.text().c_str());
}

static void test_touchcal_solve() {
	// synthetic: sx = 0.08 rx - 16 ; sy = 0.066 ry - 16
	auto map = [](int rx, int ry, int *sx, int *sy) { *sx = (int)(0.08f * rx - 16); *sy = (int)(0.066f * ry - 16); };
	int raw[3][2] = {{600, 600}, {3800, 2000}, {2200, 3600}};
	int scr[3][2];
	for (int i = 0; i < 3; i++) map(raw[i][0], raw[i][1], &scr[i][0], &scr[i][1]);
	TouchCal c;
	TEST_ASSERT_TRUE(touchcal_solve(raw, scr, &c));
	TEST_ASSERT_FLOAT_WITHIN(1e-3, 0.08, c.a);
	TEST_ASSERT_FLOAT_WITHIN(1e-3, 0.0, c.b);
	TEST_ASSERT_FLOAT_WITHIN(2.0, -16, c.c);         // screen points are whole pixels
	TEST_ASSERT_FLOAT_WITHIN(1e-3, 0.066, c.e);
	int sx, sy;
	touchcal_apply(c, 2000, 2000, &sx, &sy);
	TEST_ASSERT_INT_WITHIN(1, 144, sx);
	TEST_ASSERT_INT_WITHIN(1, 116, sy);
	touchcal_apply(c, 0, 9000, &sx, &sy);
	TEST_ASSERT_EQUAL(0, sx);
	TEST_ASSERT_EQUAL(239, sy);
}

static void test_touchcal_degenerate() {
	int scr[3][2] = {{32, 24}, {288, 120}, {160, 216}};
	int collinear[3][2] = {{100, 100}, {200, 200}, {300, 300}};
	int repeated[3][2] = {{100, 100}, {100, 100}, {3000, 2000}};
	TouchCal c;
	TEST_ASSERT_FALSE(touchcal_solve(collinear, scr, &c));
	TEST_ASSERT_FALSE(touchcal_solve(repeated, scr, &c));
	TouchCal d = touchcal_default();
	int sx, sy;
	touchcal_apply(d, 200, 240, &sx, &sy);
	TEST_ASSERT_INT_WITHIN(2, 0, sx);
	TEST_ASSERT_INT_WITHIN(2, 0, sy);
	touchcal_apply(d, 3700, 3800, &sx, &sy);
	TEST_ASSERT_INT_WITHIN(2, 319, sx);
	TEST_ASSERT_INT_WITHIN(2, 239, sy);
}

static void test_touchcal_rejects_implausible_fits() {
	// nearly collinear taps: not degenerate enough to fail the determinant, but the fit is nonsense
	int scr[3][2] = {{32, 24}, {288, 120}, {160, 216}};
	int sloppy[3][2] = {{600, 600}, {3800, 3700}, {2200, 2160}};
	TouchCal c;
	TEST_ASSERT_FALSE(touchcal_solve(sloppy, scr, &c));
	// three taps bunched in one corner of the panel
	int bunched[3][2] = {{600, 600}, {900, 700}, {700, 900}};
	TEST_ASSERT_FALSE(touchcal_solve(bunched, scr, &c));
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_themes);
	RUN_TEST(test_formats);
	RUN_TEST(test_keyentry_basic);
	RUN_TEST(test_keyentry_limits);
	RUN_TEST(test_keyentry_negative);
	RUN_TEST(test_touchcal_solve);
	RUN_TEST(test_touchcal_degenerate);
	RUN_TEST(test_touchcal_rejects_implausible_fits);
	return UNITY_END();
}
