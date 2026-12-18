#include "net.h"
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>

namespace {

constexpr uint32_t STA_TIMEOUT_MS = 30000;   // then the setup hotspot comes up as well
constexpr uint32_t AP_LINGER_MS = 10000;     // hotspot stays this long after the station connects
const char *HOST = "cyd-dds";

WebServer web(80);
String ssid_, pass_, ap_ssid_;
bool ap_on_ = false;
uint32_t sta_start_ = 0, sta_connected_at_ = 0;
bool mdns_on_ = false;
std::function<bool()> guard_;   // web page password check for /save

String html_escape(const String &s) {
	String o;
	for (size_t i = 0; i < s.length(); i++) {
		char c = s[i];
		if (c == '<') o += "&lt;";
		else if (c == '>') o += "&gt;";
		else if (c == '&') o += "&amp;";
		else if (c == '"') o += "&quot;";
		else if (c == '\'') o += "&#39;";
		else o += c;
	}
	return o;
}

// Minimal setup page (the full web UI arrives in phase 5a). Bench theme colours.
const char PAGE_HEAD[] =
	"<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
	"<title>CYD-DDS setup</title><style>"
	"body{background:#0a0c0f;color:#e6edf3;font:15px system-ui,sans-serif;margin:0;padding:24px}"
	".card{background:#10141a;border:1px solid #1e252e;border-radius:14px;padding:18px;max-width:420px;margin:auto}"
	"h1{font-size:18px;margin:0 0 14px}h1 b{color:#38bdf8}.lbl{font-size:10.5px;text-transform:uppercase;"
	"letter-spacing:.14em;color:#56616e;margin:12px 0 4px}input,select{width:100%;box-sizing:border-box;"
	"background:#0b0f13;color:#e6edf3;border:1px solid #1e252e;border-radius:8px;padding:9px}"
	"button{margin-top:16px;width:100%;background:#38bdf8;color:#001018;border:0;border-radius:8px;padding:10px;"
	"font-weight:600}.muted{color:#8b96a3;font-size:13px}</style></head><body><div class=card>"
	"<h1>CYD<b>DDS</b> setup</h1>";

void handle_setup() {
	String h = PAGE_HEAD;
	h += "<div class=muted>Status: " + html_escape(net_status().c_str()) + " &middot; " + html_escape(net_ip().c_str()) + "</div>";
	h += "<form method=post action=/save><div class=lbl>Network</div><input name=ssid list=nets autocomplete=off "
	     "maxlength=32 required value=\"" + html_escape(ssid_) + "\"><datalist id=nets>";
	int n = WiFi.scanComplete();
	if (n == WIFI_SCAN_FAILED) WiFi.scanNetworks(true);   // async; the list fills on the next load
	for (int i = 0; i < n; i++) h += "<option value=\"" + html_escape(WiFi.SSID(i)) + "\">";
	if (n >= 0) {
		WiFi.scanDelete();
		WiFi.scanNetworks(true);
	}
	h += "</datalist><div class=lbl>Password</div><input name=pass type=password maxlength=63>"
	     "<button>Save and connect</button></form>"
	     "<p class=muted>SCPI: TCP port 5025, or USB serial at 115200. Reload to refresh the network list.</p>"
	     "</div></body></html>";
	web.send(200, "text/html", h);
}

void handle_save() {
	String s = web.arg("ssid"), p = web.arg("pass");
	if (s.isEmpty() || s.length() > 32 || p.length() > 63) {
		web.send(400, "text/plain", "bad network name or password");
		return;
	}
	String h = PAGE_HEAD;
	h += "<p>Saved. Connecting to <b>" + html_escape(s) + "</b>&hellip;</p><p class=muted>When it is connected, "
	     "open <b>http://cyd-dds.local</b> from that network. The CYD's screen shows its address.</p></div></body></html>";
	web.send(200, "text/html", h);
	net_set_wifi(s.c_str(), p.c_str());
}

void start_ap() {
	if (ap_on_) return;
	WiFi.mode(ssid_.isEmpty() ? WIFI_AP : WIFI_AP_STA);
	WiFi.softAP(ap_ssid_.c_str());
	ap_on_ = true;
}

void stop_ap() {
	if (!ap_on_) return;
	WiFi.softAPdisconnect(true);
	WiFi.mode(WIFI_STA);
	ap_on_ = false;
}

void start_sta() {
	WiFi.mode(ap_on_ ? WIFI_AP_STA : WIFI_STA);
	WiFi.setHostname(HOST);
	WiFi.begin(ssid_.c_str(), pass_.c_str());
	sta_start_ = millis();
	sta_connected_at_ = 0;
}

}  // namespace

std::string net_mac_hex() {
	uint8_t m[6] = {0};
	esp_read_mac(m, ESP_MAC_WIFI_STA);   // WiFi.macAddress() reads zeros until the station interface starts
	char b[13];
	snprintf(b, sizeof b, "%02X%02X%02X%02X%02X%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
	return b;
}

void net_begin() {
	Preferences p;
	p.begin("net", true);
	ssid_ = p.getString("ssid", "");
	pass_ = p.getString("pass", "");
	p.end();
	WiFi.persistent(false);
	WiFi.setHostname(HOST);
	WiFi.mode(WIFI_STA);   // brings the radio up so the MAC is readable
	ap_ssid_ = "CYD-DDS-" + String(net_mac_hex().substr(8).c_str());
	if (ssid_.isEmpty()) start_ap();
	else start_sta();
	web.on("/save", HTTP_POST, [] {
		if (guard_ && !guard_()) return;
		handle_save();
	});
	web.begin();   // webui adds the page routes
	mdns_on_ = MDNS.begin(HOST);
	if (mdns_on_) {
		MDNS.addService("http", "tcp", 80);
		MDNS.addService("scpi-raw", "tcp", 5025);
	}
}

void net_poll() {
	web.handleClient();
	if (ssid_.isEmpty()) return;
	bool up = WiFi.status() == WL_CONNECTED;
	if (up && !sta_connected_at_) sta_connected_at_ = millis();
	if (!up) sta_connected_at_ = 0;
	if (!up && !ap_on_ && millis() - sta_start_ > STA_TIMEOUT_MS) start_ap();
	if (up && ap_on_ && millis() - sta_connected_at_ > AP_LINGER_MS) stop_ap();
}

void net_start_setup() { start_ap(); }

WebServer &net_web() { return web; }
void net_setup_page() { handle_setup(); }
bool net_has_network() { return !ssid_.isEmpty(); }
void net_set_guard(std::function<bool()> g) { guard_ = g; }

std::string net_ip() {
	if (WiFi.status() == WL_CONNECTED) return WiFi.localIP().toString().c_str();
	if (ap_on_) return WiFi.softAPIP().toString().c_str();
	return "0.0.0.0";
}

std::string net_host() { return std::string(HOST) + ".local"; }

std::string net_status() {
	if (WiFi.status() == WL_CONNECTED) return std::string("CONNECTED ") + ssid_.c_str();
	if (ap_on_) return std::string("AP ") + ap_ssid_.c_str();
	if (!ssid_.isEmpty()) return std::string("CONNECTING ") + ssid_.c_str();
	return "OFF";
}

int net_set_wifi(const std::string &ssid, const std::string &pass) {
	if (ssid.empty() || ssid.size() > 32 || pass.size() > 63) return -222;
	Preferences p;
	if (!p.begin("net", false)) return -240;
	p.putString("ssid", ssid.c_str());
	p.putString("pass", pass.c_str());
	p.end();
	ssid_ = ssid.c_str();
	pass_ = pass.c_str();
	WiFi.disconnect();
	start_sta();
	return 0;
}
