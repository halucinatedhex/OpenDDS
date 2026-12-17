// cyd-dds CYD firmware, phase 1: USB serial pass-through to the ATmega16 plus X9C pot tracking.
#include <Arduino.h>
#include <TFT_eSPI.h>
#include "cli.h"
#include "link.h"
#include "pots.h"

static TFT_eSPI tft;
static Pots pots(link_transact);
static Cli text_cli(link_transact, pots, link_error_count, link_abort_test);
static std::string line;
static bool overflow;
static uint32_t last_activity;
static bool avr_ok;

static void draw_row(int row, uint16_t color, const String &text) {
	tft.fillRect(0, 10 + row * 24, tft.width(), 22, TFT_BLACK);
	tft.setTextColor(color, TFT_BLACK);
	tft.drawString(text.substring(0, 26), 8, 10 + row * 24, 2);
}

static void show_link() {
	draw_row(1, avr_ok ? TFT_GREEN : TFT_RED, avr_ok ? "AVR v0.1" : "no AVR");
}

static void ping() {
	proto::Reply r;
	bool ok = link_transact(proto::CMD_PING, nullptr, 0, &r) == proto::LINK_OK && r.status == proto::ST_OK;
	if (ok != avr_ok) {
		avr_ok = ok;
		show_link();
	}
}

void setup() {
	Serial.begin(115200);
	link_init();
	tft.init();
	tft.setRotation(1);
	tft.fillScreen(TFT_BLACK);
	draw_row(0, TFT_WHITE, "CYD-DDS 0.1");
	ping();
	show_link();            // ping() only redraws on a change
	last_activity = millis();
}

void loop() {
	while (Serial.available()) {
		char c = (char)Serial.read();
		if (c == '\n') {
			std::string reply = overflow ? "ERR TOO_LONG" : text_cli.handle(line);
			Serial.println(reply.c_str());
			draw_row(3, TFT_CYAN, String("> ") + line.c_str());
			draw_row(4, reply.rfind("OK", 0) == 0 ? TFT_GREEN : TFT_ORANGE, reply.c_str());
			line.clear();
			overflow = false;
			last_activity = millis();
		} else if (line.size() < Cli::MAX_LINE) {
			line += c;
		} else {
			overflow = true;
		}
	}
	if (millis() - last_activity > 5000) {
		ping();
		last_activity = millis();
	}
}
