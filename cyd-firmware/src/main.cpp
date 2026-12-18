// cyd-dds CYD firmware, phase 3: SCPI instrument over USB serial and TCP 5025, Wi-Fi with a setup hotspot.
// One task (Arduino loop) owns the instrument: serial, TCP, the web server and the sweep tick are all polled here.
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "commands.h"
#include "instrument.h"
#include "lineio.h"
#include "link.h"
#include "net.h"
#include "pots.h"
#include "scpi.h"
#include "store_nvs.h"
#include "tcp.h"
#include "version.h"

static TFT_eSPI tft;
static Pots pots(link_transact);
static NvsStore store;
static Instrument inst(link_transact, pots, &store);
static scpi::Parser parser;
static LineAssembler serial_lines;
static uint32_t last_ping, last_net_draw;
static int avr_state = -1;   // -1 unknown, 0 absent, 1 present
static std::string avr_ver, net_shown;

static void draw_row(int row, uint16_t color, const String &text) {
	tft.fillRect(0, 8 + row * 22, tft.width(), 20, TFT_BLACK);
	tft.setTextColor(color, TFT_BLACK);
	tft.drawString(text.substring(0, 38), 6, 8 + row * 22, 2);
}

static void draw_state() {
	const State &s = inst.state();
	static const char *W[] = {"SIN", "SQU", "TRI", "RAMP", "NRAM", "ECG", "NOIS", "USER"};
	char b[64];
	snprintf(b, sizeof b, "%s %.6g Hz  %s", W[(int)s.wave], s.freq, s.output ? "ON" : "off");
	draw_row(3, s.output ? TFT_GREEN : TFT_LIGHTGREY, b);
	snprintf(b, sizeof b, "%.3g Vpp  offset %.3g V%s%s", s.vpp, s.offset, s.sweep ? "  SWEEP" : "", s.hs ? "  HS" : "");
	draw_row(4, TFT_LIGHTGREY, b);
}

static void ping() {
	proto::Reply r;
	bool ok = link_transact(proto::CMD_PING, nullptr, 0, &r) == proto::LINK_OK && r.status == proto::ST_OK && r.len == 3;
	if (ok) avr_ver = std::to_string(r.payload[1]) + "." + std::to_string(r.payload[2]);
	if ((int)ok != avr_state) {
		avr_state = ok;
		draw_row(1, ok ? TFT_GREEN : TFT_RED, ok ? String("AVR v") + avr_ver.c_str() : String("no AVR"));
	}
}

static void draw_net() {
	std::string s = net_status() + "  " + net_ip();
	if (tcp_clients()) s += "  tcp:" + std::to_string(tcp_clients());
	if (s == net_shown) return;
	net_shown = s;
	draw_row(2, s.rfind("CONNECTED", 0) == 0 ? TFT_CYAN : TFT_YELLOW, s.c_str());
}

static std::string handle_line(const std::string &line) {
	std::string r = parser.execute(line);
	draw_row(6, TFT_CYAN, String("> ") + line.substr(0, 40).c_str());
	draw_row(7, parser.error_count() ? TFT_ORANGE : TFT_GREEN,
	         r.empty() ? (parser.error_count() ? "(error queued)" : "ok") : r.substr(0, 40).c_str());
	return r;
}

void setup() {
	Serial.setRxBufferSize(4096);   // a binary DATA:USER block arrives in one burst; must precede begin()
	Serial.begin(115200);
	link_init();
	tft.init();
	tft.setRotation(1);
	tft.fillScreen(TFT_BLACK);
	draw_row(0, TFT_WHITE, "CYD-DDS " CYD_VERSION);
	ping();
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
	register_commands(parser, inst, link_transact, pots, net, sys);
	inst.on_change = draw_state;
	tcp_begin(handle_line, [] { parser.push_error(-102); });
	draw_state();
	last_ping = millis();
}

void loop() {
	uint8_t buf[128];
	size_t n = 0;
	while (n < sizeof buf && Serial.available()) buf[n++] = (uint8_t)Serial.read();
	if (n) {
		serial_lines.feed(buf, n, [](const std::string &line) {
			std::string r = handle_line(line);
			if (!r.empty()) Serial.println(r.c_str());
		}, [] { parser.push_error(-102); });
		last_ping = millis();
	}
	tcp_poll();
	net_poll();
	inst.tick(millis());
	if (millis() - last_ping > 5000) {
		if (!inst.state().sweep) ping();
		last_ping = millis();
	}
	if (millis() - last_net_draw > 1000) {
		draw_net();
		last_net_draw = millis();
	}
}
