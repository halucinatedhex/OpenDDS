#include "webui.h"
#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <WiFi.h>
#include <esp_random.h>
#include "generated/web_assets.h"
#include "net.h"
#include "version.h"
#include "webapi.h"

namespace {

constexpr uint32_t STATE_MIN_MS = 100;    // coalesce state pushes (a sweep changes state up to 50 times a second)
constexpr uint32_t INFO_EVERY_MS = 5000;
const char *AUTH_USER = "cyd";

WebSocketsServer wss(81);
scpi::Parser *parser_;
Instrument *inst_;
WebInfoFn fn_;
String password_;
std::string token_;
bool state_dirty_ = false, info_dirty_ = false;
uint32_t last_state_ = 0, last_info_ = 0;

const WebAsset *find_asset(const String &path) {
	for (size_t i = 0; i < WEB_ASSET_COUNT; i++)
		if (path == WEB_ASSETS[i].path) return &WEB_ASSETS[i];
	return nullptr;
}

std::vector<std::string> own_hosts() {
	return {net_host(), WiFi.localIP().toString().c_str(), WiFi.softAPIP().toString().c_str()};
}

// A form post from another site (CSRF) carries that site's Origin; a browser always sends Origin on POST.
bool same_origin() {
	WebServer &w = net_web();
	if (!w.hasHeader("Origin")) return true;   // not a browser
	if (webapi::origin_ok(w.header("Origin").c_str(), own_hosts())) return true;
	w.send(403, "text/plain", "cross-site request refused");
	return false;
}

bool authorised() {
	WebServer &w = net_web();
	if (password_.isEmpty() || w.authenticate(AUTH_USER, password_.c_str())) return true;
	w.requestAuthentication(BASIC_AUTH, "CYD-DDS");
	return false;
}

void send_asset(const WebAsset *a) {
	WebServer &w = net_web();
	w.sendHeader("Content-Encoding", "gzip");
	w.sendHeader("Cache-Control", "no-cache");
	w.send_P(200, a->mime, (const char *)a->gz, a->len);
}

std::string info_json() {
	return webapi::info_json(CYD_VERSION, fn_.avr ? fn_.avr() : "", fn_.theme ? fn_.theme() : "BENCH", "NOMINAL",
	                         net_ip(), net_status(), !password_.isEmpty());
}

void on_ws(uint8_t num, WStype_t type, uint8_t *payload, size_t len) {
	switch (type) {
	case WStype_CONNECTED: {
		std::string url((const char *)payload, len);
		if (!webapi::token_ok(url, password_.isEmpty() ? "" : token_)) {
			wss.disconnect(num);
			return;
		}
		String s = webapi::state_json(inst_->state()).c_str();
		wss.sendTXT(num, s);
		String i = info_json().c_str();
		wss.sendTXT(num, i);
		break;
	}
	case WStype_TEXT: {
		std::string r = webapi::handle(std::string((const char *)payload, len), *parser_);
		if (!r.empty()) wss.sendTXT(num, r.c_str(), r.size());
		break;
	}
	default:
		break;
	}
}

}  // namespace

void webui_begin(scpi::Parser &parser, Instrument &inst, const WebInfoFn &fn) {
	parser_ = &parser;
	inst_ = &inst;
	fn_ = fn;
	Preferences p;
	if (p.begin("web", true)) {
		password_ = p.getString("pass", "");
		p.end();
	}
	char t[17];
	snprintf(t, sizeof t, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
	token_ = t;

	WebServer &w = net_web();
	w.on("/", HTTP_GET, [] {
		if (!authorised()) return;
		if (net_has_network()) send_asset(find_asset("/index.html"));
		else net_setup_page();   // first start: only the hotspot, so the setup page is what's needed
	});
	w.on("/setup.html", HTTP_GET, [] { if (authorised()) net_setup_page(); });
	w.on("/api/token", HTTP_GET, [] {
		if (!authorised()) return;
		net_web().sendHeader("Cache-Control", "no-store");
		net_web().send(200, "text/plain", password_.isEmpty() ? "" : token_.c_str());
	});
	w.onNotFound([] {
		WebServer &w = net_web();
		const WebAsset *a = find_asset(w.uri());
		if (a) {
			if (authorised()) send_asset(a);
			return;
		}
		w.sendHeader("Location", "/");
		w.send(302, "text/plain", "");
	});
	static const char *collect[] = {"Origin"};
	w.collectHeaders(collect, 1);
	net_set_guard([] { return same_origin() && authorised(); });   // /save changes the Wi-Fi
	wss.onValidateHttpHeader([](String name, String value) {
		if (!name.equalsIgnoreCase("Origin")) return true;
		// only pages served by this CYD; other sites the visitor has open must not reach the generator
		return webapi::origin_ok(value.c_str(), own_hosts());
	}, nullptr, 0);
	wss.begin();
	wss.onEvent(on_ws);
}

void webui_poll() {
	wss.loop();
	uint32_t now = millis();
	if (state_dirty_ && now - last_state_ >= STATE_MIN_MS) {
		state_dirty_ = false;
		last_state_ = now;
		String s = webapi::state_json(inst_->state()).c_str();
		wss.broadcastTXT(s);
	}
	if (info_dirty_ || now - last_info_ >= INFO_EVERY_MS) {
		info_dirty_ = false;
		last_info_ = now;
		String i = info_json().c_str();
		wss.broadcastTXT(i);
	}
}

void webui_state_changed() { state_dirty_ = true; }
void webui_info_changed() { info_dirty_ = true; }

std::string webui_diag() {
	size_t total = 0;
	for (size_t i = 0; i < WEB_ASSET_COUNT; i++) total += WEB_ASSETS[i].len;
	return std::to_string(WEB_ASSET_COUNT) + "," + std::to_string(total);
}

int webui_set_password(const std::string &pw) {
	if (pw.size() > 63) return -222;
	for (char c : pw)
		if ((unsigned char)c < 0x20) return -224;
	Preferences p;
	if (!p.begin("web", false)) return -240;
	p.putString("pass", pw.c_str());
	p.end();
	password_ = pw.c_str();
	// new token: pages opened under the old password must authenticate again
	char t[17];
	snprintf(t, sizeof t, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
	token_ = t;
	if (!pw.empty()) wss.disconnect();
	info_dirty_ = true;
	return 0;
}

bool webui_has_password() { return !password_.isEmpty(); }
