#include "format.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static std::string sig7(double v) {
	// 7 significant digits with the decimals fixed by the integer part (tabular width)
	for (int decimals = 6; decimals >= 0; decimals--) {
		char b[32];
		snprintf(b, sizeof b, "%.*f", decimals, v);
		const char *dot = strchr(b, '.');
		size_t intdigits = dot ? (size_t)(dot - b) : strlen(b);
		if (intdigits + (size_t)decimals <= 7 || decimals == 0) return b;
	}
	return "";
}

Reading format_freq(double hz) {
	std::string s = sig7(hz);
	if (hz < 1000 && atof(s.c_str()) < 1000) return {s, "Hz"};
	return {sig7(hz / 1000), "kHz"};
}

Reading format_vpp(double v) {
	char b[24];
	snprintf(b, sizeof b, "%.3f", v);
	return {b, "Vpp"};
}

Reading format_offset(double v) {
	char b[24];
	snprintf(b, sizeof b, "%+.3f", fabs(v) < 0.0005 ? 0.0 : v);
	return {b, "V"};
}

Reading format_seconds(double s) {
	char b[24];
	snprintf(b, sizeof b, s < 100 ? "%.2f" : "%.0f", s);
	return {b, "s"};
}
