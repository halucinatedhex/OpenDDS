// Home: status strip, frequency reading, waveform segments, amplitude, offset, OUTPUT.
#include <math.h>
#include "../net.h"
#include "format.h"
#include "ui.h"
#include "ui_internal.h"

namespace ui {

static ReadingWidget freq_r, amp_r, off_r;
static lv_obj_t *wave_btn[8], *out_btn, *out_state, *out_note, *wifi_dot, *avr_lbl, *sweep_badge;

// Waveform icons, drawn in a 30x16 box
static const lv_point_precise_t ICON_SIN[] = {{0, 8}, {3, 4}, {5, 2}, {8, 1}, {10, 2}, {13, 4}, {15, 8},
                                              {18, 12}, {20, 14}, {23, 15}, {25, 14}, {28, 12}, {30, 8}};
static const lv_point_precise_t ICON_SQU[] = {{0, 14}, {0, 2}, {15, 2}, {15, 14}, {30, 14}, {30, 2}};
static const lv_point_precise_t ICON_TRI[] = {{0, 14}, {7, 2}, {15, 14}, {22, 2}, {30, 14}};
static const lv_point_precise_t ICON_RAMP[] = {{0, 14}, {14, 2}, {14, 14}, {28, 2}, {28, 14}};
static const lv_point_precise_t ICON_NRAM[] = {{0, 2}, {14, 14}, {14, 2}, {28, 14}, {28, 2}};
static const lv_point_precise_t ICON_ECG[] = {{0, 10}, {8, 10}, {10, 8}, {12, 10}, {14, 10}, {15, 13}, {17, 1},
                                              {19, 15}, {21, 10}, {25, 10}, {27, 7}, {30, 10}};
static const lv_point_precise_t ICON_NOIS[] = {{0, 8}, {3, 3}, {5, 12}, {8, 6}, {11, 14}, {13, 4}, {16, 10}, {18, 2},
                                               {21, 13}, {24, 7}, {27, 11}, {30, 5}};
struct Icon { const lv_point_precise_t *pts; uint32_t n; };
static const Icon ICONS[7] = {{ICON_SIN, 13}, {ICON_SQU, 6}, {ICON_TRI, 5}, {ICON_RAMP, 5}, {ICON_NRAM, 5},
                              {ICON_ECG, 12}, {ICON_NOIS, 12}};

static void open_freq() {
	keypad_open("FREQUENCY", KeyKind::FREQ, inst->state().freq, [](double v) { return inst->set_freq(v); });
}

void home_build(lv_obj_t *page) {
	// status strip
	lv_obj_t *brand = label(page, "CYD", &S.text, &lv_font_montserrat_16);
	lv_obj_set_pos(brand, 8, 5);
	lv_obj_t *dds = label(page, "DDS", &S.unit, &lv_font_montserrat_16);
	lv_obj_align_to(dds, brand, LV_ALIGN_OUT_RIGHT_MID, 1, 0);
	wifi_dot = box(page, 0, 0, 8, 8, nullptr);
	lv_obj_set_style_radius(wifi_dot, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_bg_opa(wifi_dot, LV_OPA_COVER, 0);
	lv_obj_align_to(wifi_dot, dds, LV_ALIGN_OUT_RIGHT_MID, 8, 0);
	avr_lbl = label(page, "AVR", &S.badge, nullptr);
	lv_obj_align_to(avr_lbl, wifi_dot, LV_ALIGN_OUT_RIGHT_MID, 8, 0);
	lv_obj_t *nominal = label(page, "NOMINAL", &S.badge, nullptr);
	lv_obj_align_to(nominal, avr_lbl, LV_ALIGN_OUT_RIGHT_MID, 4, 0);
	lv_obj_t *b_sweep = button(page, 214, 3, 32, 24, LV_SYMBOL_LOOP, &lv_font_montserrat_14);
	lv_obj_t *b_presets = button(page, 250, 3, 32, 24, LV_SYMBOL_LIST, &lv_font_montserrat_14);
	lv_obj_t *b_settings = button(page, 284, 3, 32, 24, LV_SYMBOL_SETTINGS, &lv_font_montserrat_14);
	on_click(b_sweep, [] { show_page(SWEEP); });
	on_click(b_presets, [] { show_page(PRESETS); });
	on_click(b_settings, [] { show_page(SETTINGS); });

	// frequency card
	lv_obj_t *fc = box(page, 4, 31, 312, 72, &S.card);
	lv_obj_add_flag(fc, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_style(fc, &S.btn_pressed, LV_STATE_PRESSED);
	lv_obj_t *fl = label(fc, "FREQUENCY", &S.lbl, nullptr);
	lv_obj_set_pos(fl, 2, 0);
	sweep_badge = label(fc, "SWEEP", &S.badge, nullptr);
	lv_obj_align(sweep_badge, LV_ALIGN_TOP_RIGHT, 0, 0);
	reading_create(freq_r, fc, &lv_font_montserrat_40, &lv_font_montserrat_20);
	lv_obj_set_pos(freq_r.box, 4, 14);
	on_click(fc, open_freq);

	// waveform segments
	for (int i = 0; i < 8; i++) {
		lv_obj_t *b = button(page, 5 + i * 39, 107, 37, 36, i == 7 ? "USR" : nullptr, &lv_font_montserrat_12);
		if (i < 7) {
			lv_obj_t *ln = lv_line_create(b);
			lv_obj_remove_style_all(ln);
			lv_obj_add_style(ln, &S.line, 0);
			lv_obj_add_style(ln, &S.line_on, LV_STATE_CHECKED);
			lv_line_set_points(ln, ICONS[i].pts, ICONS[i].n);
			lv_obj_set_size(ln, 31, 17);
			lv_obj_center(ln);
			lv_obj_remove_flag(ln, LV_OBJ_FLAG_CLICKABLE);
		}
		wave_btn[i] = b;
		on_click(b, [i] { report(inst->set_wave((Wave)i)); });
	}

	// amplitude and offset cards
	lv_obj_t *ac = box(page, 4, 147, 102, 89, &S.card);
	lv_obj_t *oc = box(page, 110, 147, 102, 89, &S.card);
	lv_obj_t *cards[2] = {ac, oc};
	ReadingWidget *rs[2] = {&amp_r, &off_r};
	const char *names[2] = {"AMPLITUDE", "OFFSET"};
	for (int k = 0; k < 2; k++) {
		lv_obj_add_flag(cards[k], LV_OBJ_FLAG_CLICKABLE);
		lv_obj_add_style(cards[k], &S.btn_pressed, LV_STATE_PRESSED);
		lv_obj_t *l = label(cards[k], names[k], &S.lbl, nullptr);
		lv_obj_set_pos(l, 2, 0);
		reading_create(*rs[k], cards[k], &lv_font_montserrat_20, &lv_font_montserrat_12);
		lv_obj_set_pos(rs[k]->box, 2, 30);
	}
	on_click(ac, [] {
		keypad_open("AMPLITUDE", KeyKind::VPP, inst->state().vpp, [](double v) { return inst->set_vpp(v); });
	});
	on_click(oc, [] {
		keypad_open("OFFSET", KeyKind::OFFSET, inst->state().offset, [](double v) { return inst->set_offset(v); });
	});

	// output toggle
	out_btn = button(page, 216, 147, 100, 89, nullptr, nullptr);
	lv_obj_t *ol = label(out_btn, "OUTPUT", nullptr, &lv_font_montserrat_12);
	lv_obj_align(ol, LV_ALIGN_TOP_MID, 0, 8);
	out_state = label(out_btn, "OFF", nullptr, &lv_font_montserrat_28);
	lv_obj_align(out_state, LV_ALIGN_CENTER, 0, 4);
	out_note = label(out_btn, "", nullptr, &lv_font_montserrat_12);
	lv_obj_align(out_note, LV_ALIGN_BOTTOM_MID, 0, -6);
	on_click(out_btn, [] { report(inst->set_output(!inst->state().output)); });
}

void home_refresh() {
	const State &s = inst->state();
	Reading f = format_freq(s.freq);
	reading_set(freq_r, f.value, f.unit);
	Reading a = format_vpp(s.vpp), o = format_offset(s.offset);
	reading_set(amp_r, a.value, a.unit);
	reading_set(off_r, o.value, o.unit);
	for (int i = 0; i < 8; i++) {
		set_on(wave_btn[i], (int)s.wave == i);
		if (i < 7) set_on(lv_obj_get_child(wave_btn[i], 0), (int)s.wave == i);   // the icon follows its button
	}
	set_on(out_btn, s.output);
	lv_label_set_text(out_state, s.output ? "ON" : "OFF");
	lv_label_set_text(out_note, s.hs ? "HS on" : s.sync ? "SYNC on" : "");
	if (s.sweep) lv_obj_remove_flag(sweep_badge, LV_OBJ_FLAG_HIDDEN);
	else lv_obj_add_flag(sweep_badge, LV_OBJ_FLAG_HIDDEN);
}

void home_status() {
	if (!wifi_dot) return;
	std::string st = net_status();
	uint32_t c = st.rfind("CONNECTED", 0) == 0 ? P->accent : st.rfind("AP", 0) == 0 ? 0xf59e0b : st == "OFF" ? P->bad : P->dim;
	lv_obj_set_style_bg_color(wifi_dot, col(c), 0);
	lv_obj_set_style_text_color(avr_lbl, col(avr_ok ? P->muted : P->bad), 0);
	lv_obj_set_style_border_color(avr_lbl, col(avr_ok ? P->dim : P->bad), 0);
}

}  // namespace ui
