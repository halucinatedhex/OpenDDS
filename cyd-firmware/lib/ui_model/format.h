// Number formatting for the touch UI's readings.
#pragma once
#include <string>

struct Reading {
	std::string value, unit;
};

Reading format_freq(double hz);      // 7 significant digits; Hz below 1 kHz, else kHz
Reading format_vpp(double v);        // "2.000" "Vpp"
Reading format_offset(double v);     // "+0.500" "V"
Reading format_seconds(double s);    // "1.50" "s" below 100 s, else "120" "s"
