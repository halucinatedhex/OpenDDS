// Splits a byte stream into command lines: LF ends a line, CR is dropped, telnet IAC sequences are stripped,
// and a line longer than MAX is dropped (on_overflow is called once for it). One per client.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <functional>
#include <string>

class LineAssembler {
public:
	static constexpr size_t MAX = 1024;
	void feed(const uint8_t *d, size_t n, const std::function<void(const std::string &)> &line,
	          const std::function<void()> &on_overflow);
	void reset();

private:
	std::string buf_;
	bool overflow_ = false;
	int iac_ = 0;   // 0 normal, 1 after IAC, 2 waiting for an option byte, 3 in subnegotiation, 4 IAC inside it
};
