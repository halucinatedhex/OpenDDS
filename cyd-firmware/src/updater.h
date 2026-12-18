// Updates (spec section 8): Check now fetches the release manifest; Update installs the CYD image into the other
// OTA slot (size and SHA-256 checked first) or, with the bootloader present, the AVR image. A new CYD image boots
// pending-verify and must pass its health check within 60 s, or the bootloader goes back to the old one.
// Also the serial update path (SYST:UPD:LOC:*), which feeds the same OTA install.
#pragma once
#include <functional>
#include <string>
#include "commands.h"
#include "link.h"
#include "pots.h"   // LinkFn

enum HealthPart : unsigned { HEALTH_AVR = 1, HEALTH_UI = 2, HEALTH_WEB = 4, HEALTH_ALL = 7 };

struct UpdaterEnv {
	std::function<std::string()> avr_version;   // "" while the AVR isn't answering
	std::function<void()> changed;              // the phase or words changed: refresh UIs
	std::function<void(int pct)> progress;      // during a blocking install (redraw only)
	LinkFn link;                                // the AVR link, for AVR updates through its bootloader
	std::function<void()> avr_restarted;        // after an AVR update attempt: its output is off now
};

void updater_begin(const UpdaterEnv &env);
void updater_tick(uint32_t now_ms);    // runs a requested check, and the rollback health check
void updater_health(unsigned part);    // a HealthPart has come up
UpdInfo updater_hooks();

// for the touch and web UIs
void updater_check();
int updater_install(const std::string &part);   // "CYD" | "AVR"; 0 or SCPI error
std::string updater_phase();           // IDLE CHECKING UPTODATE AVAILABLE INSTALLING FAILED DONE
std::string updater_words();
bool updater_offer_cyd();
bool updater_offer_avr();
std::string updater_latest_version();
std::string updater_latest_avr();
