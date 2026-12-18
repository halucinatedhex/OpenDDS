// The web page's WebSocket protocol: JSON messages carrying SCPI lines, and pushed state/info. Host-tested.
#pragma once
#include <string>
#include <vector>
#include "instrument.h"
#include "scpi.h"

namespace webapi {

constexpr size_t MAX_CMD = 2048;

std::string json_escape(const std::string &s);   // body of a JSON string (no quotes); invalid UTF-8 -> \ufffd
std::string state_json(const State &s);
std::string info_json(const std::string &cyd, const std::string &avr, const std::string &theme, const std::string &cal,
                      const std::string &ip, const std::string &net, bool pw);
// One message {"id":<int>,"cmd":"<SCPI line>"} -> {"t":"r","id":..,"r":"..","e":<code>,"m":".."}
std::string handle(const std::string &msg, scpi::Parser &p);
// WebSocket URL check: with a password set the URL must carry ?t=<token> (or &t=); empty token = no password
bool token_ok(const std::string &url, const std::string &token);

// A browser's Origin header must name this device (a host in `hosts`, any port): stops other web sites from
// driving the generator through the visitor's browser. Clients without an Origin header aren't checked.
bool origin_ok(const std::string &origin, const std::vector<std::string> &hosts);

}  // namespace webapi
