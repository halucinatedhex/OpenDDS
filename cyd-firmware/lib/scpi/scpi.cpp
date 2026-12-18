#include "scpi.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <utility>

namespace scpi {

static std::string upper(std::string s) {
	for (auto &c : s) c = (char)toupper((unsigned char)c);
	return s;
}

const char *error_text(int code) {
	switch (code) {
	case 0: return "No error";
	case -100: return "Command error";
	case -102: return "Syntax error";
	case -104: return "Data type error";
	case -108: return "Parameter not allowed";
	case -109: return "Missing parameter";
	case -113: return "Undefined header";
	case -131: return "Invalid suffix";
	case -203: return "Command protected";
	case -221: return "Settings conflict";
	case -222: return "Data out of range";
	case -224: return "Illegal parameter value";
	case -240: return "Hardware error";
	case -310: return "System error";
	case -350: return "Queue overflow";
	default: return "Error";
	}
}

double unit_scale(const std::string &suffix, bool *ok) {
	static const struct { const char *u; double k; } T[] = {
		{"HZ", 1}, {"KHZ", 1e3}, {"MHZ", 1e6}, {"V", 1}, {"MV", 1e-3}, {"S", 1}, {"MS", 1e-3}, {"US", 1e-6}};
	std::string u = upper(suffix);
	for (auto &t : T)
		if (u == t.u) { *ok = true; return t.k; }
	*ok = false;
	return 1;
}

void Parser::add(const char *pattern, Handler h) {
	Entry e;
	e.h = std::move(h);
	const char *s = pattern;
	while (*s) {
		if (*s == ':') { s++; continue; }
		bool opt = false;
		std::string m;
		if (*s == '[') {
			opt = true;
			s++;
			while (*s && *s != ']') { if (*s != ':') m += *s; s++; }
			if (*s == ']') s++;
		} else {
			while (*s && *s != ':' && *s != '[') m += *s++;
		}
		Node n;
		n.longf = upper(m);
		for (char c : m)
			if (isupper((unsigned char)c) || isdigit((unsigned char)c) || c == '*') n.shortf += c;
		n.optional = opt;
		e.nodes.push_back(n);
	}
	entries_.push_back(std::move(e));
}

static bool match_from(const std::vector<std::pair<std::string, std::string>> &nodes, const std::vector<bool> &opt,
                       size_t i, const std::vector<std::string> &mn, size_t j) {
	if (i == nodes.size()) return j == mn.size();
	bool here = j < mn.size() && (mn[j] == nodes[i].first || mn[j] == nodes[i].second);
	if (here && match_from(nodes, opt, i + 1, mn, j + 1)) return true;
	return opt[i] && match_from(nodes, opt, i + 1, mn, j);
}

bool Parser::match(const Entry &e, const std::vector<std::string> &mn) const {
	std::vector<std::pair<std::string, std::string>> n;
	std::vector<bool> o;
	for (auto &x : e.nodes) { n.push_back({x.longf, x.shortf}); o.push_back(x.optional); }
	return match_from(n, o, 0, mn, 0);
}

void Parser::push_error(int code) {
	pushed_++;
	last_ = code;
	if (errors_.size() >= QUEUE_MAX) errors_.back() = -350;
	else errors_.push_back(code);
}

std::string Parser::pop_error() {
	int code = 0;
	if (!errors_.empty()) { code = errors_.front(); errors_.pop_front(); }
	char buf[64];
	snprintf(buf, sizeof buf, "%d,\"%s\"", code, error_text(code));
	return buf;
}

// Parses one parameter at s[i]; returns 0 or an error code. i ends at ',' / ';' / end.
static int parse_param(const std::string &s, size_t &i, Param &p) {
	while (i < s.size() && s[i] == ' ') i++;
	if (i >= s.size() || s[i] == ',' || s[i] == ';') return -102;   // empty parameter
	char c = s[i];
	p.has_unit = false;
	p.num = 0;
	if (c == '"' || c == '\'') {
		p.kind = Param::STR;
		i++;
		for (;;) {
			if (i >= s.size()) return -102;
			if (s[i] == c) {
				if (i + 1 < s.size() && s[i + 1] == c) { p.text += c; i += 2; continue; }
				i++;
				break;
			}
			p.text += s[i++];
		}
	} else if (c == '#') {
		p.kind = Param::BLOCK;
		if (i + 1 >= s.size() || !isdigit((unsigned char)s[i + 1]) || s[i + 1] == '0') return -102;
		size_t nd = (size_t)(s[i + 1] - '0');
		if (i + 2 + nd > s.size()) return -102;
		size_t len = 0;
		for (size_t k = 0; k < nd; k++) {
			char d = s[i + 2 + k];
			if (!isdigit((unsigned char)d)) return -102;
			len = len * 10 + (size_t)(d - '0');
		}
		size_t start = i + 2 + nd;
		if (start + len > s.size()) return -102;
		p.text = s.substr(start, len);
		i = start + len;
	} else if (isdigit((unsigned char)c) || c == '+' || c == '-' || c == '.') {
		p.kind = Param::NUM;
		const char *b = s.c_str() + i;
		char *e;
		double v = strtod(b, &e);
		if (e == b) return -102;
		size_t j = i + (size_t)(e - b);
		p.text = s.substr(i, j - i);
		while (j < s.size() && s[j] == ' ') j++;
		std::string suf;
		while (j < s.size() && isalpha((unsigned char)s[j])) suf += s[j++];
		if (!suf.empty()) {
			bool ok;
			double k = unit_scale(suf, &ok);
			if (!ok) return -131;
			v *= k;
			p.has_unit = true;
		}
		p.num = v;
		i = j;
	} else if (isalpha((unsigned char)c)) {
		p.kind = Param::WORD;
		while (i < s.size() && (isalnum((unsigned char)s[i]) || s[i] == '_')) p.text += (char)toupper((unsigned char)s[i++]);
	} else {
		return -102;
	}
	while (i < s.size() && s[i] == ' ') i++;
	if (i < s.size() && s[i] != ',' && s[i] != ';') return -102;
	return 0;
}

std::string Parser::execute(const std::string &line, bool remote) {
	std::string out;
	bool any = false;
	size_t i = 0;
	const std::string &s = line;
	while (i < s.size()) {
		while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
		if (i >= s.size()) break;
		if (s[i] == ';') { i++; continue; }
		// header
		std::string hdr;
		while (i < s.size() && s[i] != ' ' && s[i] != ';' && s[i] != '\t') hdr += s[i++];
		Ctx c;
		c.remote = remote;
		if (!hdr.empty() && hdr.back() == '?') { c.query = true; hdr.pop_back(); }
		if (!hdr.empty() && hdr[0] == ':') hdr.erase(0, 1);
		std::vector<std::string> mn;
		std::string cur;
		for (char ch : hdr) {
			if (ch == ':') { mn.push_back(upper(cur)); cur.clear(); }
			else cur += ch;
		}
		mn.push_back(upper(cur));
		int err = 0;
		for (auto &m : mn)
			if (m.empty()) err = -102;
		// parameters
		while (!err && i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
		if (!err && i < s.size() && s[i] != ';') {
			for (;;) {
				Param p;
				err = parse_param(s, i, p);
				if (err) break;
				c.params.push_back(std::move(p));
				if (i < s.size() && s[i] == ',') { i++; continue; }
				break;
			}
		}
		const Entry *found = nullptr;
		if (!err) {
			for (auto &e : entries_)
				if (match(e, mn)) { found = &e; break; }
			if (!found) err = -113;
		}
		if (!err) {
			found->h(c);
			err = c.err;
		}
		if (err) { push_error(err); break; }
		if (c.query) {
			if (any) out += ';';
			out += c.out;
			any = true;
		}
		if (i < s.size() && s[i] == ';') i++;
	}
	return out;
}

}  // namespace scpi
