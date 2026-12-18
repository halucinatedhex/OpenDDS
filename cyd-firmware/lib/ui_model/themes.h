// Colour palettes shared by the touch UI and (phase 5a) the web page. Copied from OpenOWON's esp32/web/css/app.css;
// translucent colours there (synth card/line, phosphor line) are composited over their background here.
#pragma once
#include <stdint.h>
#include <string>

struct Palette {
	const char *name;   // SCPI/NVS name, upper case
	const char *label;  // shown in menus
	uint32_t bg, card, card2, line, text, text2, muted, dim, accent, ink, bad;
};

constexpr int THEME_COUNT = 7;
extern const Palette THEMES[THEME_COUNT];   // index 0 = BENCH (default)
int theme_index(const std::string &name);   // case-insensitive; -1 if unknown
