#include "webapi.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

namespace webapi {

static const char *WAVE_NAMES[8] = {"SIN", "SQU", "TRI", "RAMP", "NRAM", "ECG", "NOIS", "USER"};

std::string json_escape(const std::string &s) {
	std::string o;
	for (unsigned char c : s) {
		switch (c) {
		case '"': o += "\\\""; break;
		case '\\': o += "\\\\"; break;
		case '\n': o += "\\n"; break;
		case '\r': o += "\\r"; break;
		case '\t': o += "\\t"; break;
		default:
			if (c < 0x20) {
				char b[8];
				snprintf(b, sizeof b, "\\u%04x", c);
				o += b;
			} else {
				o += (char)c;
			}
		}
	}
	return o;
}

static std::string num(double v) {
	char b[32];
	snprintf(b, sizeof b, "%.10g", v);
	return b;
}

static const char *tf(bool b) { return b ? "true" : "false"; }

std::string state_json(const State &s) {
	std::string j = "{\"t\":\"state\"";
	j += ",\"freq\":" + num(s.freq);
	j += ",\"wave\":\"" + std::string(WAVE_NAMES[(int)s.wave & 7]) + "\"";
	j += ",\"vpp\":" + num(s.vpp) + ",\"offset\":" + num(s.offset);
	j += ",\"output\":" + std::string(tf(s.output)) + ",\"sync\":" + tf(s.sync) + ",\"hs\":" + tf(s.hs);
	j += ",\"hs_freq\":" + num(s.hs_freq) + ",\"sweep\":" + tf(s.sweep);
	j += ",\"sw_start\":" + num(s.sw_start) + ",\"sw_stop\":" + num(s.sw_stop) + ",\"sw_time\":" + num(s.sw_time);
	j += ",\"sw_log\":" + std::string(tf(s.sw_log)) + "}";
	return j;
}

std::string info_json(const std::string &cyd, const std::string &avr, const std::string &theme, const std::string &cal,
                      const std::string &ip, const std::string &net, bool pw) {
	return "{\"t\":\"info\",\"cyd\":\"" + json_escape(cyd) + "\",\"avr\":\"" + json_escape(avr) + "\",\"theme\":\"" +
	       json_escape(theme) + "\",\"cal\":\"" + json_escape(cal) + "\",\"ip\":\"" + json_escape(ip) +
	       "\",\"net\":\"" + json_escape(net) + "\",\"pw\":" + tf(pw) + "}";
}

namespace {

// A minimal reader for one flat JSON object; only what the page sends: "id" (integer) and "cmd" (string).
struct Reader {
	const std::string &s;
	size_t i = 0;
	explicit Reader(const std::string &str) : s(str) {}
	void ws() { while (i < s.size() && isspace((unsigned char)s[i])) i++; }
	bool lit(char c) { ws(); if (i < s.size() && s[i] == c) { i++; return true; } return false; }
	bool str(std::string *out) {
		ws();
		if (i >= s.size() || s[i] != '"') return false;
		i++;
		while (i < s.size()) {
			char c = s[i++];
			if (c == '"') return true;
			if (c != '\\') { *out += c; continue; }
			if (i >= s.size()) return false;
			char e = s[i++];
			switch (e) {
			case 'n': *out += '\n'; break;
			case 'r': *out += '\r'; break;
			case 't': *out += '\t'; break;
			case 'b': *out += '\b'; break;
			case 'f': *out += '\f'; break;
			case 'u': {
				if (i + 4 > s.size()) return false;
				unsigned v = (unsigned)strtoul(s.substr(i, 4).c_str(), nullptr, 16);
				i += 4;
				if (v < 0x80) *out += (char)v;
				else if (v < 0x800) { *out += (char)(0xC0 | (v >> 6)); *out += (char)(0x80 | (v & 0x3F)); }
				else { *out += (char)(0xE0 | (v >> 12)); *out += (char)(0x80 | ((v >> 6) & 0x3F)); *out += (char)(0x80 | (v & 0x3F)); }
				break;
			}
			default: *out += e;   // \" \\ \/
			}
		}
		return false;
	}
	// skips any other value (number, string, true/false/null); nested objects/arrays are refused
	bool skip_value(double *as_number, bool *is_number, bool *is_string, std::string *as_string) {
		ws();
		*is_number = *is_string = false;
		if (i < s.size() && s[i] == '"') { *is_string = true; return str(as_string); }
		size_t st = i;
		while (i < s.size() && s[i] != ',' && s[i] != '}' && !isspace((unsigned char)s[i])) i++;
		std::string tok = s.substr(st, i - st);
		if (tok.empty() || tok[0] == '{' || tok[0] == '[') return false;
		char *end;
		double v = strtod(tok.c_str(), &end);
		if (*end == 0) { *is_number = true; *as_number = v; }
		return true;
	}
};

std::string reply(long id, const std::string &r, int e) {
	return "{\"t\":\"r\",\"id\":" + std::to_string(id) + ",\"r\":\"" + json_escape(r) + "\",\"e\":" +
	       std::to_string(e) + ",\"m\":\"" + json_escape(e ? scpi::error_text(e) : "") + "\"}";
}

}  // namespace

std::string handle(const std::string &msg, scpi::Parser &p) {
	Reader rd(msg);
	long id = 0;
	bool have_cmd = false;
	std::string cmd;
	if (!rd.lit('{')) return reply(0, "", -102);
	if (!rd.lit('}')) {
		for (;;) {
			std::string key;
			if (!rd.str(&key) || !rd.lit(':')) return reply(id, "", -102);
			double n = 0;
			bool isn, iss;
			std::string sv;
			if (!rd.skip_value(&n, &isn, &iss, &sv)) return reply(id, "", -102);
			if (key == "id" && isn && n == (double)(long)n && n > -1e9 && n < 1e9) id = (long)n;
			if (key == "cmd" && iss) { cmd = sv; have_cmd = true; }
			if (rd.lit(',')) continue;
			if (rd.lit('}')) break;
			return reply(id, "", -102);
		}
	}
	if (!have_cmd) return reply(id, "", -109);
	if (cmd.size() > MAX_CMD || cmd.find('\n') != std::string::npos || cmd.find('\r') != std::string::npos)
		return reply(id, "", -102);
	unsigned before = p.errors_pushed();
	std::string r = p.execute(cmd);
	int e = p.errors_pushed() != before ? p.last_error() : 0;
	return reply(id, r, e);
}

bool token_ok(const std::string &url, const std::string &token) {
	if (token.empty()) return true;
	size_t q = url.find('?');
	if (q == std::string::npos) return false;
	std::string qs = url.substr(q + 1);
	size_t pos = 0;
	while (pos <= qs.size()) {
		size_t amp = qs.find('&', pos);
		std::string kv = qs.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
		if (kv.size() > 2 && kv[0] == 't' && kv[1] == '=') {
			// constant-time compare
			std::string v = kv.substr(2);
			if (v.size() != token.size()) return false;
			unsigned char d = 0;
			for (size_t k = 0; k < v.size(); k++) d |= (unsigned char)(v[k] ^ token[k]);
			return d == 0;
		}
		if (amp == std::string::npos) break;
		pos = amp + 1;
	}
	return false;
}

}  // namespace webapi
