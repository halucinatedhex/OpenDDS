#include "ui_settings.h"
#include <Preferences.h>
#include <string.h>
#include "themes.h"

namespace {
constexpr uint8_t CAL_VERSION = 1;
struct CalBlob { uint8_t version; TouchCal cal; };
}

int settings_theme() {
	Preferences p;
	p.begin("ui", true);
	int t = p.getUChar("theme", 0);
	p.end();
	return t < THEME_COUNT ? t : 0;
}

void settings_set_theme(int index) {
	Preferences p;
	p.begin("ui", false);
	p.putUChar("theme", (uint8_t)index);
	p.end();
}

int settings_brightness() {
	Preferences p;
	p.begin("ui", true);
	int b = p.getUChar("bright", 80);
	p.end();
	return (b >= 10 && b <= 100) ? b : 80;
}

void settings_set_brightness(int percent) {
	Preferences p;
	p.begin("ui", false);
	p.putUChar("bright", (uint8_t)percent);
	p.end();
}

bool settings_cal(TouchCal *c) {
	Preferences p;
	p.begin("ui", true);
	CalBlob b;
	size_t n = p.getBytes("cal", &b, sizeof b);
	p.end();
	if (n != sizeof b || b.version != CAL_VERSION) return false;
	*c = b.cal;
	return true;
}

void settings_set_cal(const TouchCal &c) {
	CalBlob b;
	memset(&b, 0, sizeof b);
	b.version = CAL_VERSION;
	b.cal = c;
	Preferences p;
	p.begin("ui", false);
	p.putBytes("cal", &b, sizeof b);
	p.end();
}

void settings_clear_cal() {
	Preferences p;
	p.begin("ui", false);
	p.remove("cal");
	p.end();
}
