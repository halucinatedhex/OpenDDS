// Splits a byte stream into command lines: LF ends a line, CR is dropped, telnet IAC sequences are stripped,
// and a line longer than MAX is dropped (on_overflow is called once for it). The bytes of an SCPI definite-length
// block (#<n><len><bytes>, outside quotes) pass through untouched, so a block may hold LF, CR or 0xFF. One per client.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <functional>
#include <string>

// "METHOD target HTTP/x" — a browser talking HTTP to the SCPI port (cross-protocol request from a web page)
bool is_http_request_line(const std::string &line);

class LineAssembler {
public:
	static constexpr size_t MAX = 2048;   // a 256-value CSV DATA:USER line is ~1040 bytes
	void feed(const uint8_t *d, size_t n, const std::function<void(const std::string &)> &line,
	          const std::function<void()> &on_overflow);
	void reset();

private:
	std::string buf_;
	bool overflow_ = false;
	int iac_ = 0;   // 0 normal, 1 after IAC, 2 waiting for an option byte, 3 in subnegotiation, 4 IAC inside it
	char quote_ = 0;            // inside "..." or '...'
	int blk_ = 0;               // 0 none, 1 after '#', 2 reading length digits, 3 raw bytes
	size_t blk_digits_ = 0, blk_len_ = 0;
};
