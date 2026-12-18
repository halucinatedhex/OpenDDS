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

// Updates (phase 5b). Every hook optional: a command whose hook is missing answers -113.
struct UpdInfo {
	std::function<void()> check;                                // start a check (runs from loop)
	std::function<std::string()> state;                         // "\"<PHASE>\",\"<words>\""
	std::function<std::string()> latest;                        // "\"<ver>\",\"<avr ver>\",<cyd 0|1>,<avr 0|1>"
	std::function<int(const std::string &part)> install;        // "CYD" | "AVR"; 0 or SCPI error
	std::function<std::string()> url_get;                       // developer manifest URL, "" = default
	std::function<int(const std::string &)> url_set;
	std::function<int(uint32_t size, const std::string &sha256, const std::string &part)> local_begin;   // serial update; "CYD" | "AVR"
	std::function<int(const uint8_t *data, size_t n)> local_data;
	std::function<int()> local_end;
	std::function<void()> local_abort;
	std::function<void()> reboot;
	std::function<std::string()> ota_diag;                      // "<slot>,<state>,<health s left | -1>"
	std::function<void()> fail_next;                            // bench: fail the next pending-verify check
};

void register_update_commands(scpi::Parser &p, const UpdInfo &u);
