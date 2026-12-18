#include "updater.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <vector>
#include "avrupd.h"
#include "update.h"
#include "version.h"

#ifndef CYD_REPO
#define CYD_REPO ""
#endif

// The new image's health check is deferred (Arduino calls this weak hook from initArduino): updater_tick marks
// the image valid once its parts are up, or rolls back.
extern "C" bool verifyRollbackLater() { return true; }

namespace {

constexpr uint32_t HEALTH_MS = 60000;
constexpr uint32_t FAILNEXT_MS = 15000;     // a forced failure waits this long, so the bench sees PENDING first
constexpr int HTTP_TIMEOUT_MS = 15000;

UpdaterEnv env_;
std::string phase_ = "IDLE", words_;
upd::Manifest man_;
bool have_man_ = false, check_asked_ = false, busy_ = false;
std::string dev_url_;

// rollback
bool pending_ = false, fail_next_ = false;
unsigned health_ = 0;
uint32_t boot_ms_ = 0;

// serial update
esp_ota_handle_t loc_handle_ = 0;
const esp_partition_t *loc_part_ = nullptr;
upd::Download loc_dl_;
bool loc_open_ = false;
bool loc_avr_ = false;
uint32_t restart_at_ = 0;         // a restart after an AVR update, once its reply is out (0 = none)            // the serial update is for the AVR: collected in RAM, then sent over the link
std::vector<uint8_t> loc_img_;

void set(const char *phase, const std::string &words) {
	phase_ = phase;
	words_ = words;
	if (env_.changed) env_.changed();
}

constexpr size_t BUF = 4096;   // the manifest's body, or a download's chunk

bool have_room(const std::string &url, std::string *why) {
	return upd::room(upd::url_tls(url), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), BUF, why);
}

// GET url into a client; the caller reads the stream. Handles http and https (IDF certificate bundle).
struct Fetch {
	NetworkClientSecure tls;
	NetworkClient plain;
	HTTPClient http;
	int code = 0;
	bool open(const std::string &url) {
		http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
		http.setTimeout(HTTP_TIMEOUT_MS);
		http.setConnectTimeout(HTTP_TIMEOUT_MS);
		bool ok;
		if (url.compare(0, 8, "https://") == 0) {
			tls.useBuiltinCACertBundle();
			ok = http.begin(tls, url.c_str());
		} else {
			ok = http.begin(plain, url.c_str());
		}
		if (!ok) return false;
		code = http.GET();
		return code == 200;
	}
	~Fetch() { http.end(); }
};

std::string http_words(int code) {
	if (code < 0) return std::string("Couldn't reach the server (") + HTTPClient::errorToString(code).c_str() + ").";
	if (code == 404) return "The server has no release there (HTTP 404).";
	return "The server answered HTTP " + std::to_string(code) + ".";
}

void run_check() {
	std::string url = upd::manifest_url(dev_url_, CYD_REPO);
	if (url.empty()) {
		set("FAILED", "No update source set: this build has no GitHub repository (CYD_REPO). A developer manifest URL can be set over USB.");
		return;
	}
	if (WiFi.status() != WL_CONNECTED) {
		set("FAILED", "Not connected to a network (the setup hotspot has no internet).");
		return;
	}
	std::string body, why;
	if (!have_room(url, &why)) {
		set("FAILED", why);
		return;
	}
	busy_ = true;
	bool ok = false;
	{
		Fetch f;
		if (!f.open(url)) {
			why = http_words(f.code);
		} else {
			int len = f.http.getSize();
			if (len > (int)upd::BODY_MAX) {
				why = "The manifest is too long.";
			} else {
				NetworkClient *s = f.http.getStreamPtr();
				uint32_t t0 = millis();
				while ((f.http.connected() || s->available()) && body.size() <= upd::BODY_MAX && millis() - t0 < (uint32_t)HTTP_TIMEOUT_MS) {
					int c = s->read();
					if (c < 0) { delay(1); continue; }
					body += (char)c;
					if (len > 0 && (int)body.size() == len) break;
				}
				ok = upd::parse(body, &man_, &why);
			}
		}
	}
	busy_ = false;
	have_man_ = ok;
	if (!ok) {
		set("FAILED", why);
		return;
	}
	upd::Offer o = upd::offer(man_, CYD_VERSION, env_.avr_version ? env_.avr_version() : "");
	if (o.cyd) set("AVAILABLE", "Version " + man_.version + " is available (this is " CYD_VERSION ").");
	else if (o.avr) set("AVAILABLE", "An update for the waveform chip is available (" + man_.avr_version + ").");
	else set("UPTODATE", "Up to date (" CYD_VERSION ", latest release " + man_.version + ").");
}

int install_cyd() {
	std::string url, why;
	if (!upd::file_url(dev_url_, CYD_REPO, man_.tag, man_.cyd.name, &url)) return -224;
	const esp_partition_t *part = esp_ota_get_next_update_partition(nullptr);
	if (!part || man_.cyd.size > part->size) {
		set("FAILED", "The image doesn't fit the update slot.");
		return -221;
	}
	if (!have_room(url, &why)) {
		set("FAILED", why);
		return -240;
	}
	busy_ = true;
	set("INSTALLING", "Downloading " + man_.version + "…");
	bool ok = false;
	esp_ota_handle_t h = 0;
	bool opened = false;
	{
		Fetch f;
		upd::Download dl;
		dl.begin(man_.cyd);
		if (!f.open(url)) {
			why = http_words(f.code);
		} else if (!dl.length_ok(f.http.getSize(), &why)) {
			// why set
		} else if (esp_ota_begin(part, man_.cyd.size, &h) != ESP_OK) {
			why = "Couldn't prepare the update slot.";
		} else {
			opened = true;
			NetworkClient *s = f.http.getStreamPtr();
			static uint8_t buf[2048];
			uint32_t last = millis();
			int pct_shown = -1;
			bool fail = false;
			while (dl.got() < dl.size() && !fail) {
				size_t avail = s->available();
				if (!avail) {
					if (!f.http.connected() || millis() - last > (uint32_t)HTTP_TIMEOUT_MS) break;
					delay(2);
					continue;
				}
				int n = s->read(buf, avail < sizeof buf ? avail : sizeof buf);
				if (n <= 0) continue;
				last = millis();
				if (!dl.feed(buf, (size_t)n) || esp_ota_write(h, buf, (size_t)n) != ESP_OK) fail = true;
				int pct = (int)((uint64_t)dl.got() * 100 / dl.size());
				if (pct != pct_shown && env_.progress) {
					pct_shown = pct;
					env_.progress(pct);
				}
			}
			ok = !fail && dl.end(&why);
			if (fail && why.empty()) why = "Writing the update failed.";
		}
	}
	if (ok) {
		ok = esp_ota_end(h) == ESP_OK;   // also checks the image's own header and digest
		opened = false;
		if (!ok) why = "The downloaded image isn't a valid firmware image.";
		else if (esp_ota_set_boot_partition(part) != ESP_OK) { ok = false; why = "Couldn't select the new image."; }
	}
	if (opened) esp_ota_abort(h);
	busy_ = false;
	if (!ok) {
		set("FAILED", why);
		return -240;
	}
	set("DONE", "Installed " + man_.version + ". Restarting…");
	delay(1500);
	esp_restart();
	return 0;
}

// Writes img into the AVR through its bootloader (lib/avrupd). The AVR comes back with its output off, so the
// instrument is told to match.
int write_avr(const uint8_t *img, size_t n, const std::string &version) {
	busy_ = true;
	set("INSTALLING", "Updating the waveform chip" + (version.empty() ? std::string() : " to " + version) + "…");
	avrupd::Env e;
	e.link = env_.link;
	e.sleep = [](uint32_t ms) { delay(ms); };
	e.progress = env_.progress;
	std::string why;
	bool ok = env_.link && avrupd::run(img, n, e, &why);
	busy_ = false;
	if (env_.avr_restarted) env_.avr_restarted();
	if (!ok) {
		set("FAILED", why.empty() ? std::string("The AVR link isn't available.") : why);
		return -240;
	}
	// The install leaves the heap fragmented (the image buffer, screen redraws), short of the block HTTPS needs:
	// restart, as after a CYD update, but only once the reply has gone out
	set("DONE", "The waveform chip is updated" + (version.empty() ? std::string("") : " to " + version) +
	                ". Restarting…");
	restart_at_ = millis() + 2000;
	if (!restart_at_) restart_at_ = 1;
	return 0;
}

int install_avr() {
	std::string url, why;
	if (!upd::file_url(dev_url_, CYD_REPO, man_.tag, man_.avr.name, &url)) return -224;
	if (!upd::room(upd::url_tls(url), heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), BUF + man_.avr.size, &why)) {
		set("FAILED", why);
		return -240;
	}
	busy_ = true;
	set("INSTALLING", "Downloading the waveform chip's firmware " + man_.avr_version + "…");
	std::vector<uint8_t> img;
	bool ok = false;
	{
		Fetch f;
		upd::Download dl;
		dl.begin(man_.avr);
		if (!f.open(url)) {
			why = http_words(f.code);
		} else if (dl.length_ok(f.http.getSize(), &why)) {
			img.reserve(man_.avr.size);
			NetworkClient *s = f.http.getStreamPtr();
			uint8_t buf[512];
			uint32_t last = millis();
			bool fail = false;
			while (dl.got() < dl.size() && !fail) {
				size_t avail = s->available();
				if (!avail) {
					if (!f.http.connected() || millis() - last > (uint32_t)HTTP_TIMEOUT_MS) break;
					delay(2);
					continue;
				}
				int n = s->read(buf, avail < sizeof buf ? avail : sizeof buf);
				if (n <= 0) continue;
				last = millis();
				if (!dl.feed(buf, (size_t)n)) fail = true;
				else img.insert(img.end(), buf, buf + n);
			}
			ok = !fail && dl.end(&why);
			if (fail && why.empty()) why = "The download was longer than the manifest says.";
		}
	}
	busy_ = false;
	if (!ok) {
		set("FAILED", why);
		return -240;
	}
	return write_avr(img.data(), img.size(), man_.avr_version);
}

const char *state_name(esp_ota_img_states_t s) {
	switch (s) {
	case ESP_OTA_IMG_NEW: return "NEW";
	case ESP_OTA_IMG_PENDING_VERIFY: return "PENDING";
	case ESP_OTA_IMG_VALID: return "VALID";
	case ESP_OTA_IMG_INVALID: return "INVALID";
	case ESP_OTA_IMG_ABORTED: return "ABORTED";
	default: return "UNDEFINED";
	}
}

}  // namespace

void updater_begin(const UpdaterEnv &env) {
	env_ = env;
	boot_ms_ = millis();
	Preferences p;
	if (p.begin("upd", false)) {
		dev_url_ = p.getString("url", "").c_str();
		const esp_partition_t *run = esp_ota_get_running_partition();
		esp_ota_img_states_t st;
		pending_ = esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
		if (pending_ && p.getUChar("failnext", 0)) {
			fail_next_ = true;
			p.putUChar("failnext", 0);
		}
		p.end();
	}
	if (!upd::url_ok(dev_url_)) dev_url_.clear();
}

void updater_health(unsigned part) { health_ |= part; }

void updater_tick(uint32_t now) {
	if (restart_at_ && (int32_t)(now - restart_at_) >= 0) {
		Serial.flush();
		esp_restart();
	}
	if (pending_) {
		uint32_t up = now - boot_ms_;
		if (fail_next_ && up >= FAILNEXT_MS) {
			Serial.println("updater: forced health-check failure (DIAG:OTA:FAILNEXT): rolling back");
			Serial.flush();
			esp_ota_mark_app_invalid_rollback_and_reboot();
		} else if (!fail_next_ && (health_ & HEALTH_ALL) == HEALTH_ALL) {
			esp_ota_mark_app_valid_cancel_rollback();
			pending_ = false;
		} else if (up >= HEALTH_MS) {
			Serial.println("updater: health check not passed within 60 s: rolling back");
			Serial.flush();
			esp_ota_mark_app_invalid_rollback_and_reboot();
		}
	}
	if (check_asked_ && !busy_) {
		check_asked_ = false;
		run_check();
	}
}

void updater_check() {
	if (busy_ || check_asked_) return;
	check_asked_ = true;
	set("CHECKING", "Checking for updates…");   // drawn before the blocking check runs on the next tick
}

int updater_install(const std::string &part) {
	if (busy_ || loc_open_) return -221;
	if (!have_man_) return -221;
	upd::Offer o = upd::offer(man_, CYD_VERSION, env_.avr_version ? env_.avr_version() : "");
	if (part == "CYD") {
		if (!o.cyd) return -221;
		return install_cyd();
	}
	if (part == "AVR") {
		if (!o.avr) return -221;
		return install_avr();
	}
	return -224;
}

std::string updater_phase() { return phase_; }
std::string updater_words() { return words_; }
bool updater_offer_cyd() { return have_man_ && upd::offer(man_, CYD_VERSION, "").cyd; }
bool updater_offer_avr() { return have_man_ && upd::offer(man_, CYD_VERSION, env_.avr_version ? env_.avr_version() : "").avr; }
std::string updater_latest_version() { return have_man_ ? man_.version : ""; }
std::string updater_latest_avr() { return have_man_ ? man_.avr_version : ""; }

UpdInfo updater_hooks() {
	UpdInfo u;
	u.check = updater_check;
	u.state = [] {
		std::string w;
		for (char c : words_) w += c == '"' ? '\'' : c;
		return "\"" + phase_ + "\",\"" + w + "\"";
	};
	u.latest = [] {
		return "\"" + updater_latest_version() + "\",\"" + updater_latest_avr() + "\"," +
		       (updater_offer_cyd() ? "1" : "0") + "," + (updater_offer_avr() ? "1" : "0");
	};
	u.install = updater_install;
	u.url_get = [] { return dev_url_; };
	u.url_set = [](const std::string &v) {
		Preferences p;
		if (!p.begin("upd", false)) return -240;
		p.putString("url", v.c_str());
		p.end();
		dev_url_ = v;
		have_man_ = false;
		return 0;
	};
	u.local_begin = [](uint32_t size, const std::string &sha, const std::string &part) {
		if (busy_) return -221;
		if (loc_open_ && !loc_avr_) esp_ota_abort(loc_handle_);
		loc_open_ = false;
		upd::File f;
		f.ok = true;
		f.size = size;
		f.sha256 = sha;
		if (part == "AVR") {
			if (size > upd::AVR_MAX) return -222;
			loc_img_.clear();
			loc_img_.shrink_to_fit();
			loc_img_.reserve(size);
			loc_dl_.begin(f);
			loc_avr_ = loc_open_ = true;
			set("INSTALLING", "Receiving the waveform chip's firmware over USB…");
			return 0;
		}
		loc_avr_ = false;
		loc_part_ = esp_ota_get_next_update_partition(nullptr);
		if (!loc_part_ || size > loc_part_->size) return -222;
		esp_err_t e = esp_ota_begin(loc_part_, size, &loc_handle_);
		if (e != ESP_OK) {
			set("FAILED", std::string("Couldn't start the update: ") + esp_err_to_name(e));
			return -240;
		}
		loc_dl_.begin(f);
		loc_open_ = true;
		set("INSTALLING", "Receiving an update over USB…");
		return 0;
	};
	u.local_data = [](const uint8_t *b, size_t n) {
		if (!loc_open_) return -221;
		if (!loc_dl_.feed(b, n)) return -222;
		if (loc_avr_) {
			loc_img_.insert(loc_img_.end(), b, b + n);
			return 0;
		}
		esp_err_t e = esp_ota_write(loc_handle_, b, n);
		if (e != ESP_OK) {
			set("FAILED", std::string("Writing the update failed: ") + esp_err_to_name(e));
			return -240;
		}
		return 0;
	};
	u.local_end = [] {
		if (!loc_open_) return -221;
		loc_open_ = false;
		std::string why;
		if (!loc_dl_.end(&why)) {
			if (!loc_avr_) esp_ota_abort(loc_handle_);
			loc_img_.clear();
			set("FAILED", why);
			return -224;
		}
		if (loc_avr_) {
			int r = write_avr(loc_img_.data(), loc_img_.size(), "");
			loc_img_.clear();
			loc_img_.shrink_to_fit();
			return r;
		}
		esp_err_t e = esp_ota_end(loc_handle_);
		if (e != ESP_OK) {
			set("FAILED", std::string("The image isn't a valid firmware image: ") + esp_err_to_name(e));
			return -224;
		}
		e = esp_ota_set_boot_partition(loc_part_);
		if (e != ESP_OK) {
			set("FAILED", std::string("Couldn't select the new image: ") + esp_err_to_name(e));
			return -240;
		}
		set("DONE", "Installed over USB. Restart to run it (SYST:REB).");
		return 0;
	};
	u.local_abort = [] {
		if (loc_open_ && !loc_avr_) esp_ota_abort(loc_handle_);
		loc_img_.clear();
		loc_img_.shrink_to_fit();
		loc_open_ = false;
		set("IDLE", "");
	};
	u.reboot = [] {
		Serial.flush();
		delay(100);
		esp_restart();
	};
	u.ota_diag = [] {
		const esp_partition_t *run = esp_ota_get_running_partition();
		esp_ota_img_states_t st;
		const char *s = esp_ota_get_state_partition(run, &st) == ESP_OK ? state_name(st) : "UNDEFINED";
		long left = -1;
		if (pending_) {
			uint32_t up = millis() - boot_ms_;
			left = up >= HEALTH_MS ? 0 : (long)((HEALTH_MS - up) / 1000);
		}
		return std::string(run ? run->label : "?") + "," + s + "," + std::to_string(left);
	};
	u.fail_next = [] {
		Preferences p;
		if (p.begin("upd", false)) {
			p.putUChar("failnext", 1);
			p.end();
		}
	};
	return u;
}
