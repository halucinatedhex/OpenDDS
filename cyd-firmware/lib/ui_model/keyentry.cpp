#include "keyentry.h"
#include <stdlib.h>

KeyEntry::KeyEntry(double min, double max, bool allow_negative, size_t max_chars)
	: min_(min), max_(max), allow_neg_(allow_negative), max_chars_(max_chars) {
	update();
}

void KeyEntry::update() {
	std::string d = digits_.empty() ? "0" : (digits_[0] == '.' ? "0" + digits_ : digits_);
	shown_ = (neg_ ? "-" : "") + d;
}

void KeyEntry::press(char k) {
	if (k == '<') {
		if (!digits_.empty()) digits_.pop_back();
		else neg_ = false;
	} else if (k == '-') {
		if (allow_neg_) neg_ = !neg_;
	} else if (k == '.') {
		if (digits_.find('.') == std::string::npos && digits_.size() < max_chars_) digits_ += '.';
	} else if (k >= '0' && k <= '9') {
		if (shown_.size() < max_chars_) digits_ += k;
	}
	update();
}

bool KeyEntry::value(double multiplier, double *out, std::string *err) const {
	if (digits_.empty() || digits_ == ".") {
		*err = "Enter a value";
		return false;
	}
	double v = atof(digits_.c_str()) * multiplier * (neg_ ? -1 : 1);
	if (v < min_ - 1e-12 || v > max_ + 1e-12) {
		*err = "Range " + range_label;
		return false;
	}
	*out = v;
	return true;
}
