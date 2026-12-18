// cyd-dds CYD firmware: SCPI instrument over USB serial and TCP 5025, Wi-Fi with a setup hotspot, LVGL touch UI.
// One task (Arduino loop) owns the instrument: serial, TCP, the web server, the UI and the sweep tick are polled here.
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include "commands.h"
#include "display.h"
#include "instrument.h"
#include "lineio.h"
#include "link.h"
#include "net.h"
#include "pots.h"
#include "scpi.h"
#include "store_nvs.h"
#include "tcp.h"
#include "themes.h"
#include "ui_settings.h"
#include "version.h"

static Pots pots(link_transact);
static NvsStore store;
static Instrument inst(link_transact, pots, &store);
static scpi::Parser parser;
static LineAssembler serial_lines;
static lv_obj_t *status_label;

// Placeholder until the screens land (phase 4 task 3).
static void placeholder_refresh() {
	if (!status_label) return;
	const State &s = inst.state();
	lv_label_set_text_fmt(status_label, "CYD-DDS " CYD_VERSION "\n%.6g Hz  %s\n%s", s.freq, s.output ? "ON" : "off",
	                      net_status().c_str());
}

static void placeholder_screen() {
	const Palette &t = THEMES[settings_theme()];
	lv_obj_t *scr = lv_screen_active();
	lv_obj_set_style_bg_color(scr, lv_color_hex(t.bg), 0);
	lv_obj_t *card = lv_obj_create(scr);
	lv_obj_set_size(card, 300, 120);
	lv_obj_center(card);
	lv_obj_set_style_bg_color(card, lv_color_hex(t.card), 0);
	lv_obj_set_style_border_color(card, lv_color_hex(t.line), 0);
	lv_obj_set_style_radius(card, 14, 0);
	status_label = lv_label_create(card);
	lv_obj_set_style_text_color(status_label, lv_color_hex(t.text), 0);
	lv_obj_t *acc = lv_label_create(scr);
	lv_label_set_text(acc, "DDS");
	lv_obj_set_style_text_color(acc, lv_color_hex(t.accent), 0);
	lv_obj_set_style_text_font(acc, &lv_font_montserrat_40, 0);
	lv_obj_align(acc, LV_ALIGN_TOP_MID, 0, 4);
	placeholder_refresh();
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
		if (c.params[0].text == "DEFAULT") { settings_set_cal(touchcal_default()); display_set_cal(touchcal_default()); }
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
	SysInfo sys;
	sys.serial = net_mac_hex();
	sys.link_errors = link_error_count;
	sys.link_abort = link_abort_test;
	sys.theme_get = [] { return std::string(THEMES[settings_theme()].name); };
	sys.theme_set = [](const std::string &name) {
		int i = theme_index(name);
		if (i < 0) return -224;
		settings_set_theme(i);
		return 0;
	};
	sys.bright_get = [] { return settings_brightness(); };
	sys.bright_set = [](int b) {
		if (b < 10 || b > 100) return -222;
		settings_set_brightness(b);
		display_backlight(b);
		return 0;
	};
	register_commands(parser, inst, link_transact, pots, net, sys);
	register_device_commands();
	placeholder_screen();
	inst.on_change = placeholder_refresh;
	tcp_begin([](const std::string &line) { return parser.execute(line); }, [] { parser.push_error(-102); });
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
	inst.tick(millis());
	display_poll();
}
