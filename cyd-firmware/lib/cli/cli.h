// USB serial text protocol (temporary until SCPI in phase 3). One request line in, one reply line out.
//   PING                       -> OK DDS proto=<p> fw=<maj>.<min>
//   LINK <hex cmd+payload>     -> OK <status hex> <payload hex or ->   | ERR NO_ACK|NO_REPLY|BAD_REPLY
//   POT A|O <0..99>            -> OK | ERR BAD_ARG | ERR POT_FAILED
//   POTHOME                    -> OK | ERR POT_FAILED
//   INFO                       -> OK CYD-DDS 0.1 <link errors>
//   anything else              -> ERR BAD_COMMAND | ERR BAD_HEX | ERR TOO_LONG (line > MAX_LINE characters)
#pragma once
#include <functional>
#include <string>
#include "pots.h"

class Cli {
public:
	static constexpr size_t MAX_LINE = 300;

	Cli(LinkFn link, Pots &pots, std::function<unsigned()> link_errors);
	std::string handle(const std::string &line);

private:
	std::string do_link(const uint8_t *frame, size_t n);
	LinkFn link_;
	Pots &pots_;
	std::function<unsigned()> link_errors_;
};
