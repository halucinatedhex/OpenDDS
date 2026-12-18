// The keypad's entry: a short decimal string the user types, checked against a range on OK.
#pragma once
#include <stddef.h>
#include <string>

class KeyEntry {
public:
	KeyEntry(double min, double max, bool allow_negative, size_t max_chars = 10);
	void press(char k);                  // '0'-'9', '.', '-' (toggles the sign), '<' (backspace); else ignored
	const std::string &text() const { return shown_; }   // "0" when empty
	bool empty() const { return digits_.empty(); }
	// value = entry * multiplier; false with err set when empty or outside min..max
	bool value(double multiplier, double *out, std::string *err) const;
	std::string range_label;             // e.g. "0.01 Hz - 250 kHz", used in the error text

private:
	void update();
	double min_, max_;
	bool allow_neg_, neg_ = false;
	size_t max_chars_;
	std::string digits_, shown_;
};
