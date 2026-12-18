// Touch UI core: styles from the theme palette, widget helpers, navigation, toast, the public ui_* calls.
#include <Arduino.h>
#include "../display.h"
#include "../net.h"
#include "../ui_settings.h"
#include "../updater.h"
#include "ui.h"
#include "ui_internal.h"

namespace ui {

Instrument *inst;
const Palette *P = &THEMES[0];
Styles S;
lv_obj_t *pages[PAGE_COUNT];
bool avr_ok;
std::string avr_version = "?";

static Page current = HOME;
static lv_obj_t *toast_label;
static uint32_t toast_until, last_status;
static bool styles_ready;
static int pending_theme = -1;   // rebuilds happen in ui_tick, never inside an LVGL event callback

lv_color_t col(uint32_t rgb) { return lv_color_hex(rgb); }

static void init_styles() {
	lv_style_t *all[] = {&S.screen, &S.card, &S.lbl, &S.text, &S.muted, &S.unit, &S.btn, &S.btn_pressed,
	                     &S.btn_on, &S.btn_disabled, &S.badge, &S.toast, &S.line, &S.line_on};
	for (auto *s : all) {
		if (styles_ready) lv_style_reset(s);
		lv_style_init(s);
	}
	styles_ready = true;

	lv_style_set_bg_color(&S.screen, col(P->bg));
	lv_style_set_bg_opa(&S.screen, LV_OPA_COVER);
	lv_style_set_text_color(&S.screen, col(P->text));

	lv_style_set_bg_color(&S.card, col(P->card));
	lv_style_set_bg_opa(&S.card, LV_OPA_COVER);
	lv_style_set_border_color(&S.card, col(P->line));
	lv_style_set_border_width(&S.card, 1);
	lv_style_set_radius(&S.card, 12);
	lv_style_set_pad_all(&S.card, 6);

	lv_style_set_text_color(&S.lbl, col(P->dim));
	lv_style_set_text_font(&S.lbl, &lv_font_montserrat_12);
	lv_style_set_text_letter_space(&S.lbl, 1);

	lv_style_set_text_color(&S.text, col(P->text));
	lv_style_set_text_color(&S.muted, col(P->muted));
	lv_style_set_text_color(&S.unit, col(P->accent));

	lv_style_set_bg_color(&S.btn, col(P->card2));
	lv_style_set_bg_opa(&S.btn, LV_OPA_COVER);
	lv_style_set_border_color(&S.btn, col(P->line));
	lv_style_set_border_width(&S.btn, 1);
	lv_style_set_radius(&S.btn, 8);
	lv_style_set_text_color(&S.btn, col(P->text));
	lv_style_set_line_color(&S.btn, col(P->text2));
	lv_style_set_line_width(&S.btn, 2);
	lv_style_set_line_rounded(&S.btn, true);

	lv_style_set_bg_color(&S.btn_pressed, col(P->line));

	lv_style_set_bg_color(&S.btn_on, col(P->accent));
	lv_style_set_border_color(&S.btn_on, col(P->accent));
	lv_style_set_text_color(&S.btn_on, col(P->ink));
	lv_style_set_line_color(&S.btn_on, col(P->ink));

	lv_style_set_text_color(&S.btn_disabled, col(P->dim));
	lv_style_set_line_color(&S.btn_disabled, col(P->dim));

	lv_style_set_border_color(&S.badge, col(P->dim));
	lv_style_set_border_width(&S.badge, 1);
	lv_style_set_radius(&S.badge, 4);
	lv_style_set_pad_hor(&S.badge, 4);
	lv_style_set_pad_ver(&S.badge, 1);
	lv_style_set_text_color(&S.badge, col(P->muted));
	lv_style_set_text_font(&S.badge, &lv_font_montserrat_12);

	lv_style_set_line_color(&S.line, col(P->text2));   // line colour is not inherited from the button
	lv_style_set_line_width(&S.line, 2);
	lv_style_set_line_rounded(&S.line, true);
	lv_style_set_line_color(&S.line_on, col(P->ink));

	lv_style_set_bg_opa(&S.toast, LV_OPA_COVER);
	lv_style_set_radius(&S.toast, 8);
	lv_style_set_pad_hor(&S.toast, 10);
	lv_style_set_pad_ver(&S.toast, 6);
	lv_style_set_text_font(&S.toast, &lv_font_montserrat_14);
}

static void fn_event_cb(lv_event_t *e) {
	auto *fn = static_cast<std::function<void()> *>(lv_event_get_user_data(e));
	if (lv_event_get_code(e) == LV_EVENT_DELETE) delete fn;
	else (*fn)();
}

void on_event(lv_obj_t *obj, lv_event_code_t code, std::function<void()> fn) {
	auto *heap_fn = new std::function<void()>(std::move(fn));
	lv_obj_add_event_cb(obj, fn_event_cb, code, heap_fn);
	lv_obj_add_event_cb(obj, fn_event_cb, LV_EVENT_DELETE, heap_fn);
}

void on_click(lv_obj_t *obj, std::function<void()> fn) { on_event(obj, LV_EVENT_CLICKED, std::move(fn)); }

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, lv_style_t *style) {
	lv_obj_t *o = lv_obj_create(parent);
	lv_obj_remove_style_all(o);
	if (style) lv_obj_add_style(o, style, 0);
	lv_obj_set_pos(o, x, y);
	lv_obj_set_size(o, w, h);
	lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
	return o;
}

lv_obj_t *label(lv_obj_t *parent, const char *text, lv_style_t *style, const lv_font_t *font) {
	lv_obj_t *l = lv_label_create(parent);
	if (style) lv_obj_add_style(l, style, 0);
	if (font) lv_obj_set_style_text_font(l, font, 0);
	lv_label_set_text(l, text);
	return l;
}

lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, const char *text, const lv_font_t *font) {
	lv_obj_t *b = lv_button_create(parent);
	lv_obj_remove_style_all(b);
	lv_obj_add_style(b, &S.btn, 0);
	lv_obj_add_style(b, &S.btn_pressed, LV_STATE_PRESSED);
	lv_obj_add_style(b, &S.btn_on, LV_STATE_CHECKED);
	lv_obj_add_style(b, &S.btn_disabled, LV_STATE_DISABLED);
	lv_obj_set_pos(b, x, y);
	lv_obj_set_size(b, w, h);
	lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
	if (text) {
		lv_obj_t *l = lv_label_create(b);
		lv_obj_set_style_text_font(l, font ? font : &lv_font_montserrat_14, 0);
		lv_label_set_text(l, text);
		lv_obj_center(l);
	}
	return b;
}

void set_on(lv_obj_t *btn, bool on) {
	if (on) lv_obj_add_state(btn, LV_STATE_CHECKED);
	else lv_obj_remove_state(btn, LV_STATE_CHECKED);
}

lv_obj_t *header(lv_obj_t *page, const char *title) {
	lv_obj_t *h = box(page, 0, 0, 320, 30, nullptr);
	lv_obj_t *back = button(h, 4, 3, 40, 24, LV_SYMBOL_LEFT, &lv_font_montserrat_14);
	on_click(back, [] { show_page(HOME); });
	lv_obj_t *t = label(h, title, &S.lbl, &lv_font_montserrat_14);
	lv_obj_align(t, LV_ALIGN_LEFT_MID, 54, 0);
	return h;
}

std::string err_text(int err) {
	switch (err) {
	case -222: return "Out of range (limit +/-5 V peak)";
	case -224: return "Not allowed";
	case -240: return "AVR not answering";
	default: return "Error " + std::to_string(err);
	}
}

void report(int err) {
	if (err) ui_toast(err_text(err), true);
	ui_refresh();
}

// Tabular reading
void reading_create(ReadingWidget &r, lv_obj_t *parent, const lv_font_t *font, const lv_font_t *unit_font) {
	r.font = font;
	r.cell_w = lv_font_get_glyph_width(font, '0', 0);
	r.dot_w = lv_font_get_glyph_width(font, '.', 0) + 2;
	int h = lv_font_get_line_height(font);
	r.box = box(parent, 0, 0, r.cell_w * 10 + 60, h, nullptr);
	lv_obj_remove_flag(r.box, LV_OBJ_FLAG_CLICKABLE);
	for (auto &c : r.cells) {
		c = label(r.box, "", &S.text, font);
		lv_obj_set_width(c, r.cell_w);
		lv_obj_set_style_text_align(c, LV_TEXT_ALIGN_CENTER, 0);
	}
	r.unit = label(r.box, "", &S.unit, unit_font);
}

void reading_set(ReadingWidget &r, const std::string &value, const std::string &unit) {
	int x = 0;
	for (int i = 0; i < 10; i++) {
		lv_obj_t *c = r.cells[i];
		if (i >= (int)value.size()) {
			lv_obj_add_flag(c, LV_OBJ_FLAG_HIDDEN);
			continue;
		}
		char s[2] = {value[i], 0};
		int w = value[i] == '.' ? r.dot_w : r.cell_w;
		lv_obj_remove_flag(c, LV_OBJ_FLAG_HIDDEN);
		lv_label_set_text(c, s);
		lv_obj_set_width(c, w);
		lv_obj_set_pos(c, x, 0);
		x += w;
	}
	lv_label_set_text(r.unit, unit.c_str());
	lv_obj_align(r.unit, LV_ALIGN_BOTTOM_LEFT, x + 6, -lv_font_get_line_height(r.font) / 8);
	lv_obj_set_width(r.box, x + 6 + lv_obj_get_width(r.unit) + 60);
}

void show_page(Page p) {
	keypad_close();
	for (int i = 0; i < PAGE_COUNT; i++) {
		if (!pages[i]) continue;
		if (i == p) lv_obj_remove_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
		else lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
	}
	current = p;
	display_touch_enable(p != CALIB);   // calibration reads raw touches itself
	if (p == PRESETS) presets_refresh();
	if (p == SETTINGS) settings_refresh();
}

static void build_all(Page show) {
	lv_obj_t *scr = lv_screen_active();
	keypad_close(true);
	lv_obj_clean(scr);
	lv_obj_clean(lv_layer_top());
	toast_label = nullptr;
	init_styles();
	lv_obj_remove_style_all(scr);
	lv_obj_add_style(scr, &S.screen, 0);
	lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
	for (int i = 0; i < PAGE_COUNT; i++) pages[i] = box(scr, 0, 0, 320, 240, nullptr);
	home_build(pages[HOME]);
	sweep_build(pages[SWEEP]);
	presets_build(pages[PRESETS]);
	settings_build(pages[SETTINGS]);
	calib_build(pages[CALIB]);
	toast_label = label(lv_layer_top(), "", &S.toast, nullptr);
	lv_obj_add_flag(toast_label, LV_OBJ_FLAG_HIDDEN);
	show_page(show);
	ui_refresh();
	home_status();
}

}  // namespace ui

using namespace ui;

void ui_begin(Instrument &i) {
	inst = &i;
	P = &THEMES[settings_theme()];
	TouchCal c;
	bool calibrated = settings_cal(&c);
	int rx, ry;
	bool held = display_raw_touch(&rx, &ry);   // screen held during start-up: recover from a bad calibration
	build_all(HOME);
	if (!calibrated || held) calib_start();
}

void ui_refresh() {
	if (!pages[HOME]) return;
	home_refresh();
	sweep_refresh();
}

void ui_set_theme(int index) {
	if (index < 0 || index >= THEME_COUNT) return;
	pending_theme = index;
}

void ui_set_avr(bool ok, const std::string &version) {
	avr_ok = ok;
	if (ok) avr_version = version;
	home_status();
}

void ui_update_changed() {
	using namespace ui;
	display_touch_enable(current != CALIB && updater_phase() != "INSTALLING");
	if (current == SETTINGS) settings_refresh();
	if (updater_phase() == "FAILED") ui_toast(updater_words(), true);
	else if (updater_phase() == "UPTODATE" || updater_phase() == "AVAILABLE" || updater_phase() == "DONE")
		ui_toast(updater_words(), false);
}

void ui_update_progress(int pct) {
	using namespace ui;
	display_touch_enable(false);   // nothing may run the instrument while the install holds the loop
	if (current == SETTINGS) updates_progress(pct);
	lv_timer_handler();
}

void ui_toast(const std::string &text, bool error) {
	if (!toast_label) return;
	lv_label_set_text(toast_label, text.c_str());
	lv_obj_set_style_bg_color(toast_label, col(error ? P->bad : P->accent), 0);
	lv_obj_set_style_text_color(toast_label, col(error ? 0x000000 : P->ink), 0);
	lv_obj_remove_flag(toast_label, LV_OBJ_FLAG_HIDDEN);
	lv_obj_align(toast_label, LV_ALIGN_BOTTOM_MID, 0, -6);
	lv_obj_move_foreground(toast_label);
	toast_until = millis() + 2500;
}

void ui_tick(uint32_t now) {
	if (pending_theme >= 0) {
		P = &THEMES[pending_theme];
		pending_theme = -1;
		build_all(current == CALIB ? HOME : current);
	}
	if (calib_active()) calib_poll();
	if (toast_label && toast_until && (int32_t)(now - toast_until) >= 0) {
		lv_obj_add_flag(toast_label, LV_OBJ_FLAG_HIDDEN);
		toast_until = 0;
	}
	if (now - last_status >= 500) {
		last_status = now;
		home_status();
		if (current == SETTINGS) settings_refresh();
	}
}

void ui_calibration_cancel() {
	if (calib_active()) show_page(HOME);
}
