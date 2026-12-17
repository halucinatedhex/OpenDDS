#include "cli.h"
#include <stdio.h>
#include <utility>

using namespace proto;

Cli::Cli(LinkFn link, Pots &pots, std::function<unsigned()> link_errors, std::function<bool()> abort_test)
	: link_(std::move(link)), pots_(pots), link_errors_(std::move(link_errors)), abort_test_(std::move(abort_test)) {}

static const char *link_err_text(LinkErr e) {
	switch (e) {
	case LINK_NO_ACK: return "ERR NO_ACK";
	case LINK_NO_REPLY: return "ERR NO_REPLY";
	default: return "ERR BAD_REPLY";
	}
}

static bool parse_pos(const std::string &s, int *out) {
	if (s.empty() || s.size() > 2) return false;
	int v = 0;
	for (char c : s) {
		if (c < '0' || c > '9') return false;
		v = v * 10 + (c - '0');
	}
	*out = v;
	return true;
}

std::string Cli::do_link(const uint8_t *frame, size_t n) {
	Reply r;
	LinkErr e = link_(frame[0], &frame[1], n - 1, &r);
	if (e != LINK_OK) return link_err_text(e);
	char st[3], body[2 * MAX_PAYLOAD + 1];
	hex_encode(&r.status, 1, st);
	hex_encode(r.payload, r.len, body);
	return std::string("OK ") + st + " " + (r.len ? body : "-");
}

std::string Cli::handle(const std::string &raw) {
	if (raw.size() > MAX_LINE) return "ERR TOO_LONG";
	std::string line = raw;
	while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();

	if (line == "PING") {
		Reply r;
		LinkErr e = link_(CMD_PING, nullptr, 0, &r);
		if (e != LINK_OK) return link_err_text(e);
		if (r.status != ST_OK || r.len != 3) return "ERR BAD_REPLY";
		char buf[48];
		snprintf(buf, sizeof buf, "OK DDS proto=%u fw=%u.%u", r.payload[0], r.payload[1], r.payload[2]);
		return buf;
	}
	if (line == "LINK" || line.rfind("LINK ", 0) == 0) {
		uint8_t frame[1 + MAX_PAYLOAD];
		size_t n = 0;
		std::string hex = line.size() > 5 ? line.substr(5) : "";
		if (!hex_decode(hex.c_str(), frame, sizeof frame, &n)) return "ERR BAD_HEX";
		return do_link(frame, n);
	}
	if (line.rfind("POT ", 0) == 0) {
		// "POT A 40": exactly one letter, one space, then 1-2 digits
		if (line.size() < 7 || line[5] != ' ') return "ERR BAD_ARG";
		int pot = line[4] == 'A' ? Pots::AMPLITUDE : line[4] == 'O' ? Pots::OFFSET : -1;
		int pos;
		if (pot < 0 || !parse_pos(line.substr(6), &pos) || pos > Pots::MAX_POS) return "ERR BAD_ARG";
		return pots_.set(pot, pos) ? "OK" : "ERR POT_FAILED";
	}
	if (line == "POTHOME") {
		bool a = pots_.home(Pots::AMPLITUDE);   // amplitude first: lowest gain before the offset moves
		bool o = pots_.home(Pots::OFFSET);
		return (a && o) ? "OK" : "ERR POT_FAILED";
	}
	if (line == "LINKABORT" && abort_test_) return abort_test_() ? "OK" : "ERR NO_ACK";
	if (line == "INFO") {
		char buf[40];
		snprintf(buf, sizeof buf, "OK CYD-DDS 0.1 %u", link_errors_());
		return buf;
	}
	return "ERR BAD_COMMAND";
}
