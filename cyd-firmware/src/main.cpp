// cyd-dds CYD firmware: SCPI instrument over USB serial and TCP 5025, Wi-Fi with a setup hotspot, LVGL touch UI.
// One task (Arduino loop) owns the instrument: serial, TCP, the web server, the UI and the sweep tick are polled here.
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include "commands.h"
#include "display.h"
#include "instrument.h"
#include "lineio.h"
#include "avrupd.h"
#include "link.h"
#include "net.h"
#include "pots.h"
#include "scpi.h"
#include "store_nvs.h"
#include "tcp.h"
#include "themes.h"
#include "ui/ui.h"
#include "ui_settings.h"
#include "version.h"
#include "updater.h"
#include "webui.h"

static Pots pots(link_transact);
static NvsStore store;
static Instrument inst(link_transact, pots, &store);
static scpi::Parser parser;
static LineAssembler serial_lines;
static uint32_t last_ping;
static std::string avr_version;   // "" while the AVR isn't answering

static void ping() {
	proto::Reply r;
	bool ok = link_transact(proto::CMD_PING, nullptr, 0, &r) == proto::LINK_OK && r.status == proto::ST_OK && r.len == 3;
	if (ok && r.payload[1] == 0 && r.payload[2] == 0) {
		// 0.0 is the AVR bootloader, waiting: start the application if it's valid (BOOT_RUN refuses otherwise)
		proto::Reply rr;
		link_transact(avrupd::CMD_BOOT_RUN, nullptr, 0, &rr);
	}
	std::string v = ok ? std::to_string(r.payload[1]) + "." + std::to_string(r.payload[2]) : std::string();
	ui_set_avr(ok, v);
	updater_health(HEALTH_AVR);   // the link ran (answered, or reported the AVR absent)
	if (v != avr_version) {
		avr_version = v;
		webui_info_changed();
	}
}

static bool is_screen_query(const std::string &l) {
	std::string u;
	for (char c : l) if (c != ' ' && c != '\r') u += (char)toupper((unsigned char)c);
	return u == "DIAG:SCREEN?" || u == "DIAGNOSTIC:SCREEN?";
}

static void register_device_commands() {
	using scpi::Ctx;
	using scpi::Param;
	parser.add("DIAGnostic:TOUCH", [](Ctx &c) {
		if (c.query) { c.err = -113; return; }
		if (c.params.size() < 2) { c.err = -109; return; }
		if (c.params.size() > 3) { c.err = -108; return; }
		for (auto &p : c.params) if (p.kind != Param::NUM) { c.err = -104; return; }
		double x = c.params[0].num, y = c.params[1].num, ms = c.params.size() == 3 ? c.params[2].num : 120;
		if (x < 0 || x > 319 || y < 0 || y > 239 || ms < 10 || ms > 5000) { c.err = -222; return; }
		display_inject((int)x, (int)y, (uint32_t)ms);
	});
	parser.add("DIAGnostic:TOUCHCAL", [](Ctx &c) {
		if (c.query) { TouchCal t; c.out = settings_cal(&t) ? "1" : "0"; return; }
		if (c.params.size() != 1 || c.params[0].kind != Param::WORD) { c.err = -109; return; }
		if (c.params[0].text == "DEFAULT") {
			settings_set_cal(touchcal_default());
			display_set_cal(touchcal_default());
			ui_calibration_cancel();
		}
		else if (c.params[0].text == "CLEAR") settings_clear_cal();
		else c.err = -224;
	});
	parser.add("DIAGnostic:HEAP", [](Ctx &c) {
		if (!c.query) { c.err = -113; return; }
		c.out = std::to_string(ESP.getFreeHeap()) + "," + std::to_string(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
	});
}

void setup() {
	Serial.setRxBufferSize(4096);   // a binary DATA:USER block arrives in one burst; must precede begin()
	Serial.begin(115200);
	link_init();
	display_begin();
	display_backlight(settings_brightness());
	TouchCal cal;
	if (settings_cal(&cal)) display_set_cal(cal);
	int e = inst.begin();
	if (e) parser.push_error(e);
	net_begin();

	NetInfo net;
	net.ip = net_ip;
	net.host = net_host;
	net.status = net_status;
	net.set_wifi = net_set_wifi;
	net.set_page_pass = webui_set_password;
	net.has_page_pass = webui_has_password;
	SysInfo sys;
	sys.serial = net_mac_hex();
	sys.link_errors = link_error_count;
	sys.link_abort = link_abort_test;
	sys.theme_get = [] { return std::string(THEMES[settings_theme()].name); };
	sys.theme_set = [](const std::string &name) {
		int i = theme_index(name);
		if (i < 0) return -224;
		settings_set_theme(i);
		ui_set_theme(i);
		webui_info_changed();
		return 0;
	};
	sys.web_info = webui_diag;
	sys.bright_get = [] { return settings_brightness(); };
	sys.bright_set = [](int b) {
		if (b < 10 || b > 100) return -222;
		settings_set_brightness(b);
		display_backlight(b);
		return 0;
	};
	register_commands(parser, inst, link_transact, pots, net, sys);
	UpdaterEnv uenv;
	uenv.avr_version = [] { return avr_version; };
	uenv.changed = [] {
		ui_update_changed();
		webui_info_changed();
	};
	uenv.progress = ui_update_progress;
	uenv.link = link_transact;
	uenv.avr_restarted = [] {
		inst.set_output(false);   // the AVR comes back stopped
		ping();
	};
	updater_begin(uenv);
	register_update_commands(parser, updater_hooks());
	register_device_commands();
	ui_begin(inst);
	updater_health(HEALTH_UI);
	WebInfoFn wfn;
	wfn.avr = [] { return avr_version; };
	wfn.theme = [] { return std::string(THEMES[settings_theme()].name); };
	webui_begin(parser, inst, wfn);
	updater_health(HEALTH_WEB);
	inst.on_change = [] {
		ui_refresh();
		webui_state_changed();
	};
	ping();
	last_ping = millis();
	tcp_begin([](const std::string &line) { return parser.execute(line, true); }, [] { parser.push_error(-102); });
}

void loop() {
	uint8_t buf[128];
	size_t n = 0;
	while (n < sizeof buf && Serial.available()) buf[n++] = (uint8_t)Serial.read();
	if (n) {
		serial_lines.feed(buf, n, [](const std::string &line) {
			if (is_screen_query(line)) {
				display_stream_screen(Serial);
				return;
			}
			std::string r = parser.execute(line);
			if (!r.empty()) Serial.println(r.c_str());
		}, [] { parser.push_error(-102); });
	}
	tcp_poll();
	net_poll();
	webui_poll();
	inst.tick(millis());
	if (millis() - last_ping > 5000) {
		if (!inst.state().sweep) ping();   // keeps the AVR badge honest; skipped while sweeping
		last_ping = millis();
	}
	ui_tick(millis());
	display_poll();
	updater_tick(millis());
}
