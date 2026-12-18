// The SCPI command set (docs/scpi.md) bound to the instrument, plus the DIAGnostic subtree for the bench.
#pragma once
#include <functional>
#include <string>
#include "instrument.h"
#include "pots.h"
#include "scpi.h"
#include "version.h"

struct NetInfo {
	std::function<std::string()> ip, host, status;
	std::function<int(const std::string &ssid, const std::string &pass)> set_wifi;   // 0 or SCPI error
	std::function<int(const std::string &pass)> set_page_pass;   // web page password; "" clears; 0 or SCPI error
	std::function<bool()> has_page_pass;
};

struct SysInfo {
	std::string serial;                      // MAC as hex, for *IDN?
	std::function<unsigned()> link_errors;   // CYD-side failed link attempts
	std::function<bool()> link_abort;        // test-only abandoned frame; false if no ack
	std::function<std::string()> theme_get;  // display theme name (upper case)
	std::function<int(const std::string &)> theme_set;   // 0 or -224
	std::function<int()> bright_get;         // backlight percent
	std::function<int(int)> bright_set;      // 0 or -222
	std::function<std::string()> web_info;   // DIAG:WEB? "<assets>,<gz bytes>"
};

void register_commands(scpi::Parser &p, Instrument &inst, LinkFn link, Pots &pots, const NetInfo &net,
                       const SysInfo &sys);
