// The web page: embedded assets on the port 80 server, and the live WebSocket on port 81 (webapi protocol).
// Polled from loop(), so the instrument keeps a single owner.
#pragma once
#include <functional>
#include <string>
#include "instrument.h"
#include "scpi.h"

struct WebInfoFn {
	std::function<std::string()> avr;     // AVR firmware version, "" when not answering
	std::function<std::string()> theme;   // upper case theme name
};

void webui_begin(scpi::Parser &parser, Instrument &inst, const WebInfoFn &fn);
void webui_poll();
void webui_state_changed();            // instrument changed: push state (coalesced)
void webui_info_changed();             // theme, Wi-Fi or AVR changed: push info now
std::string webui_diag();              // DIAG:WEB? "<assets>,<gz bytes>"
int webui_set_password(const std::string &pw);   // "" clears; 0 or SCPI error
bool webui_has_password();
