// Sweep, presets and settings pages.
#include <Arduino.h>
#include "../display.h"
#include "../net.h"
#include "../ui_settings.h"
#include "../updater.h"
#include "format.h"
#include "ui.h"
#include "ui_internal.h"
#include "version.h"

namespace ui {

// ---------------- sweep ----------------
static ReadingWidget sw_r[3];
static lv_obj_t *sw_lin, *sw_log, *sw_toggle, *sw_state;

static int set_sweep_field(int which, double v) {
	const State &s = inst->state();
	double a = s.sw_start, b = s.sw_stop, t = s.sw_time;
	(which == 0 ? a : which == 1 ? b : t) = v;
	return inst->set_sweep_params(a, b, t, s.sw_log);
}

void sweep_build(lv_obj_t *page) {
	header(page, "SWEEP");
	const char *names[3] = {"START", "STOP", "TIME"};
	for (int i = 0; i < 3; i++) {
		lv_obj_t *row = box(page, 4, 33 + i * 42, 312, 38, &S.card);
		lv_obj_set_style_pad_all(row, 4, 0);
		lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
		lv_obj_add_style(row, &S.btn_pressed, LV_STATE_PRESSED);
		lv_obj_t *l = label(row, names[i], &S.lbl, nullptr);
		lv_obj_align(l, LV_ALIGN_LEFT_MID, 4, 0);
		reading_create(sw_r[i], row, &lv_font_montserrat_20, &lv_font_montserrat_12);
		lv_obj_set_pos(sw_r[i].box, 90, 3);
		on_click(row, [i] {
			const State &s = inst->state();
			if (i == 2)
				keypad_open("SWEEP TIME", KeyKind::SECONDS, s.sw_time, [](double v) { return set_sweep_field(2, v); });
			else
				keypad_open(i == 0 ? "SWEEP START" : "SWEEP STOP", KeyKind::FREQ, i == 0 ? s.sw_start : s.sw_stop,
				            [i](double v) { return set_sweep_field(i, v); });
		});
	}
	sw_lin = button(page, 4, 162, 74, 74, "LIN", &lv_font_montserrat_16);
	sw_log = button(page, 82, 162, 74, 74, "LOG", &lv_font_montserrat_16);
	auto spacing = [](bool log) {
		const State &s = inst->state();
		report(inst->set_sweep_params(s.sw_start, s.sw_stop, s.sw_time, log));
	};
	on_click(sw_lin, [spacing] { spacing(false); });
	on_click(sw_log, [spacing] { spacing(true); });
	sw_toggle = button(page, 162, 162, 154, 74, nullptr, nullptr);
	lv_obj_t *tl = label(sw_toggle, "SWEEP", nullptr, &lv_font_montserrat_12);
	lv_obj_align(tl, LV_ALIGN_TOP_MID, 0, 8);
	sw_state = label(sw_toggle, "OFF", nullptr, &lv_font_montserrat_28);
	lv_obj_align(sw_state, LV_ALIGN_CENTER, 0, 6);
	on_click(sw_toggle, [] { report(inst->set_sweep(!inst->state().sweep)); });
}

void sweep_refresh() {
	if (!sw_toggle) return;
	const State &s = inst->state();
	Reading a = format_freq(s.sw_start), b = format_freq(s.sw_stop), t = format_seconds(s.sw_time);
	reading_set(sw_r[0], a.value, a.unit);
	reading_set(sw_r[1], b.value, b.unit);
	reading_set(sw_r[2], t.value, t.unit);
	set_on(sw_lin, !s.sw_log);
	set_on(sw_log, s.sw_log);
	set_on(sw_toggle, s.sweep);
	lv_label_set_text(sw_state, s.sweep ? "ON" : "OFF");
}

// ---------------- presets ----------------
static lv_obj_t *slot_title[limits::PRESETS], *slot_text[limits::PRESETS];
static const char *WAVE_NAMES[8] = {"SIN", "SQU", "TRI", "RAMP", "NRAM", "ECG", "NOIS", "USER"};

void presets_build(lv_obj_t *page) {
	lv_obj_t *h = header(page, "PRESETS");
	lv_obj_t *hint = label(h, "tap: recall   hold: save", &S.muted, &lv_font_montserrat_12);
	lv_obj_align(hint, LV_ALIGN_RIGHT_MID, -8, 0);
	for (int i = 0; i < limits::PRESETS; i++) {
		int c = i % 5, r = i / 5;
		lv_obj_t *b = button(page, 4 + c * 63, 34 + r * 103, 59, 99, nullptr, nullptr);
		slot_title[i] = label(b, std::to_string(i).c_str(), nullptr, &lv_font_montserrat_20);
		lv_obj_align(slot_title[i], LV_ALIGN_TOP_MID, 0, 6);
		slot_text[i] = label(b, "", nullptr, &lv_font_montserrat_12);
		lv_obj_set_width(slot_text[i], 55);
		lv_obj_set_style_text_align(slot_text[i], LV_TEXT_ALIGN_CENTER, 0);
		lv_obj_align(slot_text[i], LV_ALIGN_BOTTOM_MID, 0, -6);
		on_event(b, LV_EVENT_SHORT_CLICKED, [i] {
			State s;
			if (!inst->peek(i, s)) {
				ui_toast("Slot " + std::to_string(i) + " is empty - hold to save", true);
				return;
			}
			int e = inst->recall(i);
			if (!e) ui_toast("Recalled slot " + std::to_string(i), false);
			report(e);
		});
		on_event(b, LV_EVENT_LONG_PRESSED, [i] {
			int e = inst->save(i);
			if (!e) ui_toast("Saved to slot " + std::to_string(i), false);
			else report(e);
			presets_refresh();
		});
	}
}

void presets_refresh() {
	for (int i = 0; i < limits::PRESETS; i++) {
		if (!slot_text[i]) return;
		State s;
		if (!inst->peek(i, s)) {
			lv_label_set_text(slot_text[i], "empty");
			continue;
		}
		Reading f = format_freq(s.freq);
		char b[64];
		// trim the reading to 4 significant digits for the small slot
		std::string v = f.value.substr(0, f.value.find('.') == std::string::npos ? f.value.size() : f.value.find('.') + 3);
		snprintf(b, sizeof b, "%s %s\n%s\n%.2g V", v.c_str(), f.unit.c_str(), WAVE_NAMES[(int)s.wave], s.vpp);
		lv_label_set_text(slot_text[i], b);
	}
}

// ---------------- settings ----------------
static lv_obj_t *wifi_txt, *theme_btn_lbl, *bright_slider, *ver_txt, *upd_txt, *upd_btn, *upd_btn_lbl;

static lv_obj_t *settings_row(lv_obj_t *page, int i, const char *name) {
	lv_obj_t *row = box(page, 4, 33 + i * 34, 312, 31, &S.card);
	lv_obj_set_style_pad_all(row, 2, 0);
	lv_obj_t *l = label(row, name, &S.lbl, nullptr);
	lv_obj_align(l, LV_ALIGN_LEFT_MID, 6, 0);
	return row;
}

void settings_build(lv_obj_t *page) {
	header(page, "SETTINGS");
	lv_obj_t *r0 = settings_row(page, 0, "WI-FI");
	wifi_txt = label(r0, "", &S.text, &lv_font_montserrat_12);
	lv_obj_set_width(wifi_txt, 160);
	lv_label_set_long_mode(wifi_txt, LV_LABEL_LONG_CLIP);
	lv_obj_set_style_text_line_space(wifi_txt, -2, 0);
	lv_obj_align(wifi_txt, LV_ALIGN_LEFT_MID, 60, 0);
	lv_obj_t *ap = button(r0, 226, 1, 80, 25, "Hotspot", &lv_font_montserrat_12);
	on_click(ap, [] { net_start_setup(); ui_toast("Setup hotspot on", false); });

	lv_obj_t *r1 = settings_row(page, 1, "THEME");
	lv_obj_t *tb = button(r1, 166, 1, 140, 25, nullptr, nullptr);
	theme_btn_lbl = label(tb, "", nullptr, &lv_font_montserrat_14);
	lv_obj_center(theme_btn_lbl);
	on_click(tb, [] {
		int next = (int)(P - THEMES + 1) % THEME_COUNT;
		settings_set_theme(next);
		ui_set_theme(next);
	});

	lv_obj_t *r2 = settings_row(page, 2, "BRIGHTNESS");
	bright_slider = lv_slider_create(r2);
	lv_slider_set_range(bright_slider, 10, 100);
	lv_obj_set_size(bright_slider, 170, 8);
	lv_obj_align(bright_slider, LV_ALIGN_RIGHT_MID, -16, 0);
	lv_obj_set_style_bg_color(bright_slider, col(P->line), LV_PART_MAIN);
	lv_obj_set_style_bg_color(bright_slider, col(P->accent), LV_PART_INDICATOR);
	lv_obj_set_style_bg_color(bright_slider, col(P->accent), LV_PART_KNOB);
	on_event(bright_slider, LV_EVENT_VALUE_CHANGED, [] { display_backlight((int)lv_slider_get_value(bright_slider)); });
	on_event(bright_slider, LV_EVENT_RELEASED, [] { settings_set_brightness((int)lv_slider_get_value(bright_slider)); });

	lv_obj_t *r3 = settings_row(page, 3, "TOUCH");
	lv_obj_t *cb = button(r3, 206, 1, 100, 25, "Calibrate", &lv_font_montserrat_12);
	on_click(cb, [] { calib_start(); });

	lv_obj_t *r4 = settings_row(page, 4, "VERSIONS");
	ver_txt = label(r4, "", &S.text, &lv_font_montserrat_12);
	lv_obj_align(ver_txt, LV_ALIGN_LEFT_MID, 90, 0);

	lv_obj_t *r5 = settings_row(page, 5, "UPDATES");
	upd_btn = button(r5, 206, 1, 100, 25, nullptr, nullptr);
	upd_btn_lbl = label(upd_btn, "Check now", nullptr, &lv_font_montserrat_12);
	lv_obj_center(upd_btn_lbl);
	on_click(upd_btn, [] {
		// one button: Check now, or Install what the last check offered (the CYD first, then the AVR)
		if (updater_phase() == "AVAILABLE" && updater_offer_cyd()) updater_install("CYD");
		else if (updater_phase() == "AVAILABLE" && updater_offer_avr()) updater_install("AVR");
		else updater_check();
	});
	upd_txt = label(r5, "", &S.text, &lv_font_montserrat_12);
	lv_obj_set_width(upd_txt, 112);
	lv_label_set_long_mode(upd_txt, LV_LABEL_LONG_CLIP);
	lv_obj_align(upd_txt, LV_ALIGN_LEFT_MID, 90, 0);
}

static void updates_refresh() {
	if (!upd_txt) return;
	std::string ph = updater_phase(), t, b = "Check now";
	if (ph == "CHECKING") t = "Checking...";
	else if (ph == "UPTODATE") t = "Up to date";
	else if (ph == "AVAILABLE") {
		t = updater_offer_cyd() ? updater_latest_version() + " available" : "AVR " + updater_latest_avr() + " ready";
		b = updater_offer_cyd() ? "Install" : "Install AVR";
	} else if (ph == "INSTALLING") t = "Installing...";
	else if (ph == "FAILED") t = "Failed";
	else if (ph == "DONE") t = "Restarting...";
	lv_label_set_text(upd_txt, t.c_str());
	lv_label_set_text(upd_btn_lbl, b.c_str());
	if (ph == "CHECKING" || ph == "INSTALLING" || ph == "DONE") lv_obj_add_state(upd_btn, LV_STATE_DISABLED);
	else lv_obj_remove_state(upd_btn, LV_STATE_DISABLED);
}

void updates_progress(int pct) {
	if (!upd_txt) return;
	char b[24];
	snprintf(b, sizeof b, "Installing %d%%", pct);
	lv_label_set_text(upd_txt, b);
}

void settings_refresh() {
	if (!wifi_txt) return;
	std::string w = net_status() + "\n" + net_ip();
	lv_label_set_text(wifi_txt, w.c_str());
	lv_label_set_text(theme_btn_lbl, (std::string(P->label) + "  " LV_SYMBOL_RIGHT).c_str());
	if (!lv_obj_has_state(bright_slider, LV_STATE_PRESSED))
		lv_slider_set_value(bright_slider, settings_brightness(), LV_ANIM_OFF);
	std::string v = "CYD " CYD_VERSION "   AVR " + (avr_ok ? avr_version : std::string("not answering"));
	lv_label_set_text(ver_txt, v.c_str());
	updates_refresh();
}

}  // namespace ui
