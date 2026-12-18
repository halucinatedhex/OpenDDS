#include "commands.h"
#include "update.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace proto;
using scpi::Ctx;
using scpi::Param;

namespace {

std::string fmt(double v) {
	char b[32];
	snprintf(b, sizeof b, "%.10g", v);
	return b;
}

// Handler wrappers: reject the wrong form (query vs command) with -113.
scpi::Handler query_only(std::function<void(Ctx &)> f) {
	return [f](Ctx &c) {
		if (!c.query) { c.err = -113; return; }
		f(c);
	};
}
scpi::Handler command_only(std::function<void(Ctx &)> f) {
	return [f](Ctx &c) {
		if (c.query) { c.err = -113; return; }
		f(c);
	};
}

bool one_param(Ctx &c) {
	if (c.params.empty()) { c.err = -109; return false; }
	if (c.params.size() > 1) { c.err = -108; return false; }
	return true;
}

// Numeric parameter with MIN/MAX; returns false (and sets c.err) on a bad one.
bool num_param(Ctx &c, double mn, double mx, double *v) {
	if (!one_param(c)) return false;
	const Param &p = c.params[0];
	if (p.kind == Param::NUM) { *v = p.num; return true; }
	if (p.kind == Param::WORD && (p.text == "MIN" || p.text == "MINIMUM")) { *v = mn; return true; }
	if (p.kind == Param::WORD && (p.text == "MAX" || p.text == "MAXIMUM")) { *v = mx; return true; }
	c.err = p.kind == Param::WORD ? -224 : -104;
	return false;
}

bool int_param(Ctx &c, int *v) {
	if (!one_param(c)) return false;
	const Param &p = c.params[0];
	if (p.kind != Param::NUM) { c.err = -104; return false; }
	if (p.num != floor(p.num)) { c.err = -224; return false; }
	*v = (int)p.num;
	return true;
}

bool bool_param(Ctx &c, bool *v) {
	if (!one_param(c)) return false;
	const Param &p = c.params[0];
	if (p.kind == Param::WORD && p.text == "ON") { *v = true; return true; }
	if (p.kind == Param::WORD && p.text == "OFF") { *v = false; return true; }
	if (p.kind == Param::NUM && (p.num == 0 || p.num == 1)) { *v = p.num == 1; return true; }
	c.err = (p.kind == Param::WORD || p.kind == Param::NUM) ? -224 : -104;
	return false;
}

// A word matching a long form or its short form (e.g. SINusoid -> SIN / SINUSOID).
bool word_is(const std::string &w, const char *longf) {
	std::string L, S;
	for (const char *s = longf; *s; s++) {
		L += (char)toupper((unsigned char)*s);
		if (isupper((unsigned char)*s)) S += *s;
	}
	return w == L || w == S;
}

struct WaveName { Wave w; const char *name; const char *shortf; };
const WaveName WAVES[] = {
	{Wave::SIN, "SINusoid", "SIN"}, {Wave::SQU, "SQUare", "SQU"}, {Wave::TRI, "TRIangle", "TRI"},
	{Wave::RAMP, "RAMP", "RAMP"}, {Wave::NRAMP, "NRAMp", "NRAM"}, {Wave::ECG, "ECG", "ECG"},
	{Wave::NOIS, "NOISe", "NOIS"}, {Wave::USER, "USER", "USER"}};

void set_err(Ctx &c, int e) { if (e) c.err = e; }

}  // namespace

void register_commands(scpi::Parser &p, Instrument &inst, LinkFn link, Pots &pots, const NetInfo &net,
                       const SysInfo &sys) {
	scpi::Parser *P = &p;
	Instrument *I = &inst;
	Pots *PT = &pots;

	auto avr_version = [link](uint8_t *maj, uint8_t *min, uint8_t *proto_v) {
		Reply r;
		if (link(CMD_PING, nullptr, 0, &r) != LINK_OK || r.status != ST_OK || r.len != 3) return false;
		*proto_v = r.payload[0];
		*maj = r.payload[1];
		*min = r.payload[2];
		return true;
	};

	// --- IEEE 488.2 commons ---
	p.add("*IDN", query_only([sys, avr_version](Ctx &c) {
		uint8_t maj, min, pv;
		std::string avr = "?";
		if (avr_version(&maj, &min, &pv)) avr = std::to_string(maj) + "." + std::to_string(min);
		c.out = "CYD-DDS,DDS-1," + sys.serial + "," CYD_VERSION "/" + avr;
	}));
	p.add("*RST", command_only([I](Ctx &c) { set_err(c, I->reset()); }));
	p.add("*CLS", command_only([P](Ctx &) { P->clear_errors(); }));
	p.add("*OPC", [](Ctx &c) { if (c.query) c.out = "1"; });
	p.add("*SAV", command_only([I](Ctx &c) { int n; if (int_param(c, &n)) set_err(c, I->save(n)); }));
	p.add("*RCL", command_only([I](Ctx &c) { int n; if (int_param(c, &n)) set_err(c, I->recall(n)); }));
	p.add("SYSTem:ERRor[:NEXT]", query_only([P](Ctx &c) { c.out = P->pop_error(); }));
	p.add("SYSTem:VERSion", query_only([](Ctx &c) { c.out = "1999.0"; }));

	// --- output ---
	p.add("OUTPut[:STATe]", [I](Ctx &c) {
		if (c.query) { c.out = I->state().output ? "1" : "0"; return; }
		bool on;
		if (bool_param(c, &on)) set_err(c, I->set_output(on));
	});
	p.add("OUTPut:SYNC", [I](Ctx &c) {
		if (c.query) { c.out = I->state().sync ? "1" : "0"; return; }
		bool on;
		if (bool_param(c, &on)) set_err(c, I->set_sync(on));
	});

	// --- frequency and function ---
	p.add("[SOURce:]FREQuency[:CW]", [I](Ctx &c) {
		if (c.query) { c.out = fmt(I->state().freq); return; }
		double v;
		if (num_param(c, limits::FREQ_MIN, limits::FREQ_MAX, &v)) set_err(c, I->set_freq(v));
	});
	p.add("[SOURce:]FUNCtion[:SHAPe]", [I](Ctx &c) {
		if (c.query) {
			for (auto &w : WAVES)
				if (w.w == I->state().wave) c.out = w.shortf;
			return;
		}
		if (!one_param(c)) return;
		const Param &pa = c.params[0];
		if (pa.kind != Param::WORD) { c.err = -104; return; }
		for (auto &w : WAVES)
			if (word_is(pa.text, w.name)) { set_err(c, I->set_wave(w.w)); return; }
		c.err = -224;
	});
	p.add("[SOURce:]DATA:USER", [I](Ctx &c) {
		if (c.query) {
			const uint8_t *u = I->user_table();
			for (int i = 0; i < 256; i++) {
				if (i) c.out += ',';
				c.out += std::to_string(u[i]);
			}
			return;
		}
		uint8_t t[256];
		if (c.params.size() == 1 && c.params[0].kind == Param::BLOCK) {
			const std::string &b = c.params[0].text;
			if (b.size() < 256) { c.err = -109; return; }
			if (b.size() > 256) { c.err = -108; return; }
			memcpy(t, b.data(), 256);
		} else {
			if (c.params.size() < 256) { c.err = -109; return; }
			if (c.params.size() > 256) { c.err = -108; return; }
			for (int i = 0; i < 256; i++) {
				const Param &pa = c.params[i];
				if (pa.kind != Param::NUM) { c.err = -104; return; }
				if (pa.num < 0 || pa.num > 255 || pa.num != floor(pa.num)) { c.err = -222; return; }
				t[i] = (uint8_t)pa.num;
			}
		}
		set_err(c, I->set_user(t));
	});

	// --- preset catalogue (for the web page) ---
	p.add("MEMory:STATe:VALid", query_only([I](Ctx &c) {
		int n;
		if (!int_param(c, &n)) return;
		if (n < 0 || n >= limits::PRESETS) { c.err = -224; return; }
		State s;
		c.out = I->peek(n, s) ? "1" : "0";
	}));
	p.add("MEMory:STATe:SUMMary", query_only([I](Ctx &c) {
		int n;
		if (!int_param(c, &n)) return;
		if (n < 0 || n >= limits::PRESETS) { c.err = -224; return; }
		State s;
		if (!I->peek(n, s)) { c.out = "\"\""; return; }
		const char *w = "SIN";
		for (auto &x : WAVES)
			if (x.w == s.wave) w = x.shortf;
		c.out = fmt(s.freq) + "," + w + "," + fmt(s.vpp) + "," + fmt(s.offset);
	}));

	// --- levels ---
	p.add("[SOURce:]VOLTage[:LEVel][:AMPLitude]", [I](Ctx &c) {
		if (c.query) { c.out = fmt(I->state().vpp); return; }
		double v;
		if (num_param(c, 0, limits::VPP_MAX, &v)) set_err(c, I->set_vpp(v));
	});
	p.add("[SOURce:]VOLTage[:LEVel]:OFFSet", [I](Ctx &c) {
		if (c.query) { c.out = fmt(I->state().offset); return; }
		double v;
		if (num_param(c, -limits::PEAK_MAX, limits::PEAK_MAX, &v)) set_err(c, I->set_offset(v));
	});

	// --- high-speed square output (PD5) ---
	p.add("HS:FREQuency", [I](Ctx &c) {
		if (c.query) { c.out = fmt(I->state().hs_freq); return; }
		double v;
		if (num_param(c, 16e6 / (2 * 1024 * 65536.0), 8e6, &v)) set_err(c, I->set_hs_freq(v));
	});
	p.add("HS:STATe", [I](Ctx &c) {
		if (c.query) { c.out = I->state().hs ? "1" : "0"; return; }
		bool on;
		if (bool_param(c, &on)) set_err(c, I->set_hs(on));
	});

	// --- sweep ---
	auto sweep_num = [I](const char *which) {
		return [I, which](Ctx &c) {
			const State &s = I->state();
			double *cur = nullptr;
			double start = s.sw_start, stop = s.sw_stop, time = s.sw_time;
			if (!strcmp(which, "start")) cur = &start;
			else if (!strcmp(which, "stop")) cur = &stop;
			else cur = &time;
			if (c.query) { c.out = fmt(*cur); return; }
			double v;
			bool t = !strcmp(which, "time");
			if (!num_param(c, t ? limits::SWEEP_TIME_MIN : limits::FREQ_MIN, t ? limits::SWEEP_TIME_MAX : limits::FREQ_MAX, &v)) return;
			*cur = v;
			set_err(c, I->set_sweep_params(start, stop, time, s.sw_log));
		};
	};
	p.add("[SOURce:]SWEep:STARt", sweep_num("start"));
	p.add("[SOURce:]SWEep:STOP", sweep_num("stop"));
	p.add("[SOURce:]SWEep:TIME", sweep_num("time"));
	p.add("[SOURce:]SWEep:SPACing", [I](Ctx &c) {
		const State &s = I->state();
		if (c.query) { c.out = s.sw_log ? "LOG" : "LIN"; return; }
		if (!one_param(c)) return;
		const Param &pa = c.params[0];
		if (pa.kind != Param::WORD) { c.err = -104; return; }
		bool log;
		if (word_is(pa.text, "LINear")) log = false;
		else if (word_is(pa.text, "LOGarithmic")) log = true;
		else { c.err = -224; return; }
		set_err(c, I->set_sweep_params(s.sw_start, s.sw_stop, s.sw_time, log));
	});
	p.add("[SOURce:]SWEep:STATe", [I](Ctx &c) {
		if (c.query) { c.out = I->state().sweep ? "1" : "0"; return; }
		bool on;
		if (bool_param(c, &on)) set_err(c, I->set_sweep(on));
	});

	p.add("CALibration:STATe", query_only([](Ctx &c) { c.out = "NOMINAL"; }));

	// --- display (touch UI) ---
	p.add("DISPlay:THEMe", [sys](Ctx &c) {
		if (!sys.theme_get || !sys.theme_set) { c.err = -113; return; }
		if (c.query) { c.out = sys.theme_get(); return; }
		if (!one_param(c)) return;
		if (c.params[0].kind != Param::WORD) { c.err = -104; return; }
		set_err(c, sys.theme_set(c.params[0].text));
	});
	p.add("DISPlay:BRIGhtness", [sys](Ctx &c) {
		if (!sys.bright_get || !sys.bright_set) { c.err = -113; return; }
		if (c.query) { c.out = std::to_string(sys.bright_get()); return; }
		int v;
		if (int_param(c, &v)) set_err(c, sys.bright_set(v));
	});

	// --- network ---
	p.add("SYSTem:COMMunicate:LAN:SSID", command_only([net](Ctx &c) {
		if (c.params.size() < 2) { c.err = -109; return; }
		if (c.params.size() > 2) { c.err = -108; return; }
		if (c.params[0].kind != Param::STR || c.params[1].kind != Param::STR) { c.err = -104; return; }
		if (c.params[0].text.empty() || c.params[0].text.size() > 32 || c.params[1].text.size() > 63) { c.err = -222; return; }
		if (net.set_wifi) set_err(c, net.set_wifi(c.params[0].text, c.params[1].text));
	}));
	p.add("SYSTem:COMMunicate:LAN:WPASsword", [net](Ctx &c) {
		if (!net.set_page_pass || !net.has_page_pass) { c.err = -113; return; }
		if (c.query) { c.out = net.has_page_pass() ? "1" : "0"; return; }   // never the password itself
		if (!one_param(c)) return;
		if (c.params[0].kind != Param::STR) { c.err = -104; return; }
		if (c.params[0].text.size() > 63) { c.err = -222; return; }
		set_err(c, net.set_page_pass(c.params[0].text));
	});
	p.add("SYSTem:COMMunicate:LAN:IP", query_only([net](Ctx &c) { c.out = net.ip ? net.ip() : ""; }));
	p.add("SYSTem:COMMunicate:LAN:HOSTname", query_only([net](Ctx &c) { c.out = net.host ? net.host() : ""; }));
	p.add("SYSTem:COMMunicate:LAN:STATus", query_only([net](Ctx &c) { c.out = net.status ? net.status() : ""; }));

	// --- diagnostics (bench use; bypass the instrument model) ---
	p.add("DIAGnostic:PING", query_only([avr_version](Ctx &c) {
		uint8_t maj, min, pv;
		if (!avr_version(&maj, &min, &pv)) { c.err = -240; return; }
		c.out = std::to_string(pv) + "," + std::to_string(maj) + "," + std::to_string(min);
	}));
	p.add("DIAGnostic:LINK", query_only([link](Ctx &c) {
		if (!one_param(c)) return;
		const Param &pa = c.params[0];
		if (pa.kind == Param::BLOCK) { c.err = -104; return; }
		uint8_t frame[1 + MAX_PAYLOAD];
		size_t n = 0;
		if (!hex_decode(pa.text.c_str(), frame, sizeof frame, &n)) { c.err = -104; return; }
		if (frame[0] == CMD_POT_STEP) { c.err = -224; return; }   // use DIAG:POT: Pots must track positions
		Reply r;
		if (link(frame[0], &frame[1], n - 1, &r) != LINK_OK) { c.err = -240; return; }
		char st[3], body[2 * MAX_PAYLOAD + 1];
		hex_encode(&r.status, 1, st);
		hex_encode(r.payload, r.len, body);
		c.out = std::string(st) + "," + (r.len ? body : "-");
	}));
	p.add("DIAGnostic:STATus", query_only([link](Ctx &c) {
		Reply r;
		if (link(CMD_STATUS, nullptr, 0, &r) != LINK_OK || r.status != ST_OK || r.len < 9) { c.err = -240; return; }
		const uint8_t *s = r.payload;
		uint32_t inc = s[2] | s[3] << 8 | s[4] << 16 | (uint32_t)s[5] << 24;
		unsigned errs = s[6] | s[7] << 8;
		char b[64];
		snprintf(b, sizeof b, "%u,%u,%lu,%u,%u", s[0], s[1], (unsigned long)inc, errs, s[8]);
		c.out = b;
	}));
	p.add("DIAGnostic:WEB", query_only([sys](Ctx &c) {
		if (!sys.web_info) { c.err = -113; return; }
		c.out = sys.web_info();
	}));
	p.add("DIAGnostic:INFO", query_only([sys](Ctx &c) { c.out = std::to_string(sys.link_errors ? sys.link_errors() : 0); }));
	p.add("DIAGnostic:POT", command_only([PT](Ctx &c) {
		if (c.params.size() < 2) { c.err = -109; return; }
		if (c.params.size() > 2) { c.err = -108; return; }
		const Param &w = c.params[0], &n = c.params[1];
		if (w.kind != Param::WORD || n.kind != Param::NUM) { c.err = -104; return; }
		int pot = w.text == "A" ? Pots::AMPLITUDE : w.text == "O" ? Pots::OFFSET : -1;
		if (pot < 0 || n.num < 0 || n.num > Pots::MAX_POS || n.num != floor(n.num)) { c.err = -224; return; }
		if (!PT->set(pot, (int)n.num)) c.err = -240;
	}));
	p.add("DIAGnostic:POTHOME", command_only([PT](Ctx &c) {
		bool a = PT->home(Pots::AMPLITUDE);   // amplitude first: lowest gain before the offset moves
		bool o = PT->home(Pots::OFFSET);
		if (!(a && o)) c.err = -240;
	}));
	p.add("DIAGnostic:LINKABORT", command_only([sys](Ctx &c) {
		if (!sys.link_abort || !sys.link_abort()) c.err = -240;
	}));
}

void register_update_commands(scpi::Parser &p, const UpdInfo &u) {
	// Over the network (TCP 5025 has no password; the web page may have none) nothing may bring in an image of
	// its own: the developer URL, the USB update and FAILNEXT are USB-only. Checking and installing a release
	// from the default source stay open.
	auto usb_only = [](Ctx &c) {
		if (c.remote) c.err = -203;
		return !c.remote;
	};
	// a command whose hook isn't there doesn't exist
	auto have = [](Ctx &c, bool h) {
		if (!h) c.err = -113;
		return h;
	};
	p.add("SYSTem:UPDate:CHECk", command_only([u, have](Ctx &c) { if (have(c, (bool)u.check)) u.check(); }));
	p.add("SYSTem:UPDate:STATe", query_only([u, have](Ctx &c) { if (have(c, (bool)u.state)) c.out = u.state(); }));
	p.add("SYSTem:UPDate:LATest", query_only([u, have](Ctx &c) { if (have(c, (bool)u.latest)) c.out = u.latest(); }));
	p.add("SYSTem:UPDate:INSTall", command_only([u, have](Ctx &c) {
		if (!have(c, (bool)u.install) || !one_param(c)) return;
		if (c.params[0].kind != Param::WORD) { c.err = -104; return; }
		const std::string &w = c.params[0].text;
		if (w != "CYD" && w != "AVR") { c.err = -224; return; }
		set_err(c, u.install(w));
	}));
	p.add("SYSTem:UPDate:URL", [u, have, usb_only](Ctx &c) {
		if (!have(c, u.url_get && u.url_set)) return;
		if (c.query) { c.out = "\"" + u.url_get() + "\""; return; }
		if (!usb_only(c)) return;
		if (!one_param(c)) return;
		if (c.params[0].kind != Param::STR) { c.err = -104; return; }
		if (!upd::url_ok(c.params[0].text)) { c.err = -224; return; }
		set_err(c, u.url_set(c.params[0].text));
	});
	p.add("SYSTem:UPDate:LOCal:BEGin", command_only([u, have, usb_only](Ctx &c) {
		if (!have(c, (bool)u.local_begin) || !usb_only(c)) return;
		if (c.params.size() < 2) { c.err = -109; return; }
		if (c.params.size() > 3) { c.err = -108; return; }
		if (c.params[0].kind != Param::NUM || c.params[1].kind != Param::STR) { c.err = -104; return; }
		std::string part = "CYD";
		if (c.params.size() == 3) {
			if (c.params[2].kind != Param::WORD) { c.err = -104; return; }
			part = c.params[2].text;
			if (part != "CYD" && part != "AVR") { c.err = -224; return; }
		}
		double n = c.params[0].num, max = part == "AVR" ? upd::AVR_MAX : upd::CYD_MAX;
		std::string sha = c.params[1].text;
		for (auto &ch : sha) ch = (char)tolower((unsigned char)ch);
		bool hex = sha.size() == 64;
		for (char ch : sha) hex &= (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
		if (n < 1 || n > max || n != (double)(uint32_t)n || !hex) { c.err = -224; return; }
		set_err(c, u.local_begin((uint32_t)n, sha, part));
	}));
	p.add("SYSTem:UPDate:LOCal:DATA", command_only([u, have, usb_only](Ctx &c) {
		if (!have(c, (bool)u.local_data) || !usb_only(c) || !one_param(c)) return;
		if (c.params[0].kind != Param::BLOCK) { c.err = -104; return; }
		const std::string &b = c.params[0].text;
		set_err(c, u.local_data((const uint8_t *)b.data(), b.size()));
	}));
	p.add("SYSTem:UPDate:LOCal:END", command_only([u, have, usb_only](Ctx &c) {
		if (have(c, (bool)u.local_end) && usb_only(c)) set_err(c, u.local_end());
	}));
	p.add("SYSTem:UPDate:LOCal:ABORt", command_only([u, have, usb_only](Ctx &c) {
		if (have(c, (bool)u.local_abort) && usb_only(c)) u.local_abort();
	}));
	p.add("SYSTem:REBoot", command_only([u, have](Ctx &c) { if (have(c, (bool)u.reboot)) u.reboot(); }));
	p.add("DIAGnostic:OTA", query_only([u, have](Ctx &c) { if (have(c, (bool)u.ota_diag)) c.out = u.ota_diag(); }));
	p.add("DIAGnostic:OTA:FAILNEXT", command_only([u, have, usb_only](Ctx &c) {
		if (have(c, (bool)u.fail_next) && usb_only(c)) u.fail_next();
	}));
}
