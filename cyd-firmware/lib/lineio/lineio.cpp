#include "lineio.h"

static constexpr uint8_t IAC = 255, SB = 250, SE = 240, WILL = 251, DONT = 254;

void LineAssembler::reset() {
	buf_.clear();
	overflow_ = false;
	iac_ = 0;
	quote_ = 0;
	blk_ = 0;
}

void LineAssembler::feed(const uint8_t *d, size_t n, const std::function<void(const std::string &)> &line,
                         const std::function<void()> &on_overflow) {
	auto put = [&](uint8_t c) {
		if (overflow_) return;
		if (buf_.size() >= MAX) {
			overflow_ = true;
			buf_.clear();
			blk_ = 0;                                     // so the next LF ends the dropped line
			quote_ = 0;
			on_overflow();
			return;
		}
		buf_ += (char)c;
	};
	for (size_t i = 0; i < n; i++) {
		uint8_t c = d[i];
		if (blk_ == 3) {                                  // raw block byte
			put(c);
			if (--blk_len_ == 0) blk_ = 0;
			continue;
		}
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
			quote_ = 0;
			blk_ = 0;
			continue;
		}
		if (blk_ == 1) {
			blk_ = (c >= '1' && c <= '9') ? 2 : 0;
			blk_digits_ = (size_t)(c - '0');
			blk_len_ = 0;
		} else if (blk_ == 2) {
			if (c >= '0' && c <= '9') {
				blk_len_ = blk_len_ * 10 + (size_t)(c - '0');
				if (--blk_digits_ == 0) blk_ = (blk_len_ && blk_len_ <= MAX) ? 3 : 0;   // longer can't fit a line
			} else {
				blk_ = 0;                                 // malformed: the parser reports it
			}
		} else if (quote_) {
			if (c == quote_) quote_ = 0;
		} else if (c == '"' || c == '\'') {
			quote_ = (char)c;
		} else if (c == '#') {
			blk_ = 1;
		}
		put(c);
	}
}

bool is_http_request_line(const std::string &line) {
	static const char *METHODS[] = {"GET", "POST", "PUT", "HEAD", "OPTIONS", "DELETE", "PATCH", "CONNECT", "TRACE"};
	size_t sp = line.find(' ');
	if (sp == std::string::npos) return false;
	std::string m = line.substr(0, sp);
	bool known = false;
	for (const char *x : METHODS) known |= m == x;
	if (!known) return false;
	size_t sp2 = line.find(' ', sp + 1);
	return sp2 != std::string::npos && line.compare(sp2 + 1, 5, "HTTP/") == 0;
}
