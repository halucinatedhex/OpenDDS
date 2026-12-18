#include "update.h"
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <map>
#include <vector>

namespace upd {

namespace {

// ---- a small JSON reader: values into a tree, depth-limited (the manifest is at most 4 KB) ----
constexpr int DEPTH_MAX = 4;

struct J {
	enum T { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
	double n = 0;
	bool b = false;
	std::string s;
	std::vector<J> a;
	std::vector<std::pair<std::string, J>> o;
	const J *get(const char *k) const {
		for (auto &kv : o)
			if (kv.first == k) return &kv.second;
		return nullptr;
	}
};

struct P {
	const std::string &s;
	size_t i = 0;
	explicit P(const std::string &x) : s(x) {}
	void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) i++; }
	bool str(std::string *out) {
		if (i >= s.size() || s[i] != '"') return false;
		i++;
		while (i < s.size()) {
			unsigned char c = (unsigned char)s[i++];
			if (c == '"') return true;
			if (c < 0x20) return false;
			if (c != '\\') { *out += (char)c; continue; }
			if (i >= s.size()) return false;
			char e = s[i++];
			switch (e) {
			case '"': case '\\': case '/': *out += e; break;
			case 'b': *out += '\b'; break;
			case 'f': *out += '\f'; break;
			case 'n': *out += '\n'; break;
			case 'r': *out += '\r'; break;
			case 't': *out += '\t'; break;
			case 'u': {
				if (i + 4 > s.size()) return false;
				for (int k = 0; k < 4; k++) if (!isxdigit((unsigned char)s[i + k])) return false;
				unsigned v = (unsigned)strtoul(s.substr(i, 4).c_str(), nullptr, 16);
				i += 4;
				*out += v < 0x80 ? (char)v : '?';   // nothing in a manifest needs more
				break;
			}
			default: return false;
			}
		}
		return false;
	}
	bool value(J *v, int depth) {
		if (depth > DEPTH_MAX) return false;
		ws();
		if (i >= s.size()) return false;
		char c = s[i];
		if (c == '{') {
			v->t = J::OBJ;
			i++;
			ws();
			if (i < s.size() && s[i] == '}') { i++; return true; }
			for (;;) {
				ws();
				std::string k;
				if (!str(&k)) return false;
				ws();
				if (i >= s.size() || s[i] != ':') return false;
				i++;
				J child;
				if (!value(&child, depth + 1)) return false;
				v->o.emplace_back(k, std::move(child));
				ws();
				if (i < s.size() && s[i] == ',') { i++; continue; }
				if (i < s.size() && s[i] == '}') { i++; return true; }
				return false;
			}
		}
		if (c == '[') {
			v->t = J::ARR;
			i++;
			ws();
			if (i < s.size() && s[i] == ']') { i++; return true; }
			for (;;) {
				J child;
				if (!value(&child, depth + 1)) return false;
				v->a.push_back(std::move(child));
				ws();
				if (i < s.size() && s[i] == ',') { i++; continue; }
				if (i < s.size() && s[i] == ']') { i++; return true; }
				return false;
			}
		}
		if (c == '"') { v->t = J::STR; return str(&v->s); }
		if (s.compare(i, 4, "true") == 0) { v->t = J::BOOL; v->b = true; i += 4; return true; }
		if (s.compare(i, 5, "false") == 0) { v->t = J::BOOL; i += 5; return true; }
		if (s.compare(i, 4, "null") == 0) { v->t = J::NUL; i += 4; return true; }
		if (c == '-' || isdigit((unsigned char)c)) {
			size_t st = i;
			while (i < s.size() && (isdigit((unsigned char)s[i]) || strchr("+-.eE", s[i]))) i++;
			char *end;
			std::string tok = s.substr(st, i - st);
			v->n = strtod(tok.c_str(), &end);
			v->t = J::NUM;
			return *end == 0;
		}
		return false;
	}
};

std::string str_of(const J &root, const char *k) {
	const J *v = root.get(k);
	return v && v->t == J::STR ? v->s : std::string();
}

bool sha_ok(const std::string &h) {
	if (h.size() != 64) return false;
	for (char c : h)
		if (!(isdigit((unsigned char)c) || (c >= 'a' && c <= 'f'))) return false;
	return true;
}

void read_file(const J &f, File *out, uint32_t max) {
	File x;
	x.name = str_of(f, "name");
	x.sha256 = str_of(f, "sha256");
	for (auto &c : x.sha256) c = (char)tolower((unsigned char)c);
	const J *sz = f.get("size");
	bool size_ok = sz && sz->t == J::NUM && sz->n >= 1 && sz->n <= max && sz->n == (double)(uint32_t)sz->n;
	if (size_ok) x.size = (uint32_t)sz->n;
	x.ok = name_ok(x.name) && size_ok && sha_ok(x.sha256);
	if (x.ok || !out->ok) *out = x;   // a good entry wins over a bad duplicate
}

bool printable_no_specials(const std::string &s) {
	for (unsigned char c : s)
		if (c <= 0x20 || c >= 0x7F || c == '"' || c == '\'' || c == '<' || c == '>' || c == '\\' || c == '`') return false;
	return true;
}

bool num(const std::string &s, size_t *i, unsigned *out) {
	size_t st = *i;
	unsigned long v = 0;
	while (*i < s.size() && isdigit((unsigned char)s[*i])) {
		v = v * 10 + (unsigned)(s[*i] - '0');
		if (v > 65535) return false;
		(*i)++;
	}
	*out = (unsigned)v;
	return *i > st;
}

}  // namespace

bool name_ok(const std::string &s) {
	if (s.empty() || s.size() > FILE_NAME_MAX || s == "." || s == "..") return false;
	for (unsigned char c : s)
		if (!(isalnum(c) || c == '.' || c == '_' || c == '-')) return false;
	return true;
}

bool parse(const std::string &json, Manifest *m, std::string *why) {
	*m = Manifest();
	if (json.size() > BODY_MAX) { *why = "The manifest is too long."; return false; }
	J root;
	P p(json);
	if (!p.value(&root, 1) || root.t != J::OBJ) { *why = "The manifest isn't readable JSON."; return false; }
	p.ws();
	if (p.i != json.size()) { *why = "The manifest has text after its end."; return false; }
	const J *fmt = root.get("format");
	if (!fmt || fmt->t != J::NUM || fmt->n != 1) { *why = "The manifest's format isn't 1."; return false; }
	m->version = str_of(root, "version");
	m->tag = str_of(root, "tag");
	Ver v;
	if (!ver(m->version, &v)) { *why = "The manifest's version can't be read."; return false; }
	if (!name_ok(m->tag)) { *why = "The manifest's tag can't be read."; return false; }
	m->date = str_of(root, "date");
	if (m->date.size() > 10) m->date.clear();
	m->notes = str_of(root, "notes");
	if (m->notes.size() > MAN_URL_MAX || !printable_no_specials(m->notes) ||
	    (m->notes.compare(0, 7, "http://") != 0 && m->notes.compare(0, 8, "https://") != 0))
		m->notes.clear();
	m->avr_version = str_of(root, "avr_version");
	if (m->avr_version.size() > 7 || !printable_no_specials(m->avr_version)) m->avr_version.clear();
	const J *files = root.get("files");
	if (files && files->t == J::ARR) {
		for (auto &f : files->a) {
			if (f.t != J::OBJ) continue;
			std::string part = str_of(f, "part");
			if (part == "cyd") read_file(f, &m->cyd, CYD_MAX);
			else if (part == "avr") read_file(f, &m->avr, AVR_MAX);
		}
	}
	return true;
}

bool ver(const std::string &s0, Ver *v) {
	std::string s = s0;
	if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s = s.substr(1);
	size_t i = 0;
	Ver r;
	if (!num(s, &i, &r.x) || i >= s.size() || s[i++] != '.') return false;
	if (!num(s, &i, &r.y) || i >= s.size() || s[i++] != '.') return false;
	if (!num(s, &i, &r.z)) return false;
	if (i < s.size()) {
		std::string rest = s.substr(i);
		if (rest == "-dev") {
			r.pre = true;
			r.rc = 0;
		} else if (rest.compare(0, 3, "-rc") == 0) {
			size_t k = 3;
			if (!num(rest, &k, &r.rc) || k != rest.size() || r.rc == 0) return false;
			r.pre = true;
		} else {
			return false;
		}
	}
	*v = r;
	return true;
}

int ver_cmp(const Ver &a, const Ver &b) {
	if (a.x != b.x) return a.x < b.x ? -1 : 1;
	if (a.y != b.y) return a.y < b.y ? -1 : 1;
	if (a.z != b.z) return a.z < b.z ? -1 : 1;
	if (a.pre != b.pre) return a.pre ? -1 : 1;   // a release is newer than its pre-releases
	if (a.rc != b.rc) return a.rc < b.rc ? -1 : 1;
	return 0;
}

bool newer(const std::string &latest, const std::string &ours) {
	Ver a, b;
	if (!ver(latest, &a) || !ver(ours, &b)) return false;
	return ver_cmp(a, b) > 0;
}

bool url_ok(const std::string &u) {
	if (u.empty()) return true;
	if (u.size() > MAN_URL_MAX) return false;
	if (u.compare(0, 7, "http://") != 0 && u.compare(0, 8, "https://") != 0) return false;
	return printable_no_specials(u);
}

std::string manifest_url(const std::string &dev_url, const std::string &repo) {
	if (!dev_url.empty()) return dev_url;
	if (repo.empty()) return "";
	return "https://github.com/" + repo + "/releases/latest/download/" + MANIFEST_NAME;
}

bool file_url(const std::string &dev_url, const std::string &repo, const std::string &tag, const std::string &name,
              std::string *out) {
	if (!name_ok(name)) return false;
	if (!dev_url.empty()) {
		size_t slash = dev_url.rfind('/');
		if (slash == std::string::npos || slash < 8) return false;   // past "https://"
		*out = dev_url.substr(0, slash + 1) + name;
		return true;
	}
	if (repo.empty() || !name_ok(tag)) return false;
	*out = "https://github.com/" + repo + "/releases/download/" + tag + "/" + name;
	return true;
}

Offer offer(const Manifest &m, const std::string &cyd_ver, const std::string &avr_ver) {
	Offer o;
	o.cyd = m.cyd.ok && newer(m.version, cyd_ver);
	o.avr = m.avr.ok && !avr_ver.empty() && !m.avr_version.empty() && m.avr_version != avr_ver;
	return o;
}

bool room(bool tls, size_t largest_block, size_t buf, std::string *why) {
	size_t need = tls ? TLS_NEED + buf : buf;
	if (largest_block >= need) return true;
	*why = "Not enough free memory in one piece for " + std::string(tls ? "HTTPS" : "the download") + " (" +
	       std::to_string(largest_block / 1024) + " KB, needs " + std::to_string(need / 1024) +
	       " KB). Restart the CYD and check again before doing anything else.";
	return false;
}

bool url_tls(const std::string &url) { return url.compare(0, 8, "https://") == 0; }

void Download::begin(const File &f) {
	size_ = f.size;
	got_ = 0;
	over_ = false;
	sha_ = f.sha256;
	h_.reset();
}

bool Download::length_ok(long content_length, std::string *why) const {
	if (content_length < 0 || (unsigned long)content_length == size_) return true;
	*why = "The server's file is " + std::to_string(content_length) + " bytes; the manifest says " +
	       std::to_string(size_) + ".";
	return false;
}

bool Download::feed(const uint8_t *b, size_t n) {
	if (over_ || n > size_ - got_) {
		over_ = true;
		return false;
	}
	h_.update(b, n);
	got_ += (uint32_t)n;
	return true;
}

bool Download::end(std::string *why) {
	if (over_) { *why = "The file is longer than the manifest says."; return false; }
	if (got_ < size_) {
		*why = "The file came up short: " + std::to_string(got_) + " of " + std::to_string(size_) + " bytes.";
		return false;
	}
	if (h_.hex() != sha_) { *why = "The file's SHA-256 doesn't match the manifest."; return false; }
	return true;
}

}  // namespace upd
