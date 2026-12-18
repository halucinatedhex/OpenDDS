#include "lineio.h"

static constexpr uint8_t IAC = 255, SB = 250, SE = 240, WILL = 251, DONT = 254;

void LineAssembler::reset() {
	buf_.clear();
	overflow_ = false;
	iac_ = 0;
}

void LineAssembler::feed(const uint8_t *d, size_t n, const std::function<void(const std::string &)> &line,
                         const std::function<void()> &on_overflow) {
	for (size_t i = 0; i < n; i++) {
		uint8_t c = d[i];
		switch (iac_) {
		case 1:   // after IAC; an escaped 0xFF (IAC IAC) is not valid in a command line and is dropped too
			iac_ = (c >= WILL && c <= DONT) ? 2 : (c == SB ? 3 : 0);
			continue;
		case 2: iac_ = 0; continue;                       // option byte
		case 3: if (c == IAC) iac_ = 4; continue;         // subnegotiation body
		case 4: iac_ = (c == SE) ? 0 : 3; continue;
		default: break;
		}
		if (c == IAC) { iac_ = 1; continue; }
		if (c == '\r') continue;
		if (c == '\n') {
			if (!overflow_) line(buf_);
			buf_.clear();
			overflow_ = false;
			continue;
		}
		if (overflow_) continue;
		if (buf_.size() >= MAX) {
			overflow_ = true;
			buf_.clear();
			on_overflow();
			continue;
		}
		buf_ += (char)c;
	}
}
