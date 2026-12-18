// Keypad: a modal on the top layer for entering one value. Unit keys commit with their multiplier; OK uses the
// base unit (Hz, Vpp/V, s). A refused value keeps the keypad open with the reason.
#include "format.h"
#include "keyentry.h"
#include "ui.h"
#include "ui_internal.h"

namespace ui {

static lv_obj_t *modal, *entry_lbl, *hint_lbl;
static KeyEntry *entry;
static std::function<int(double)> commit_fn;
static std::string range_text;

struct KindInfo { double min, max; bool neg; const char *range; const char *u1; double m1; const char *u2; double m2; const char *base; };
static KindInfo info(KeyKind k) {
	switch (k) {
	case KeyKind::FREQ: return {0.01, 250000, false, "0.01 Hz - 250 kHz", "kHz", 1e3, "Hz", 1, "Hz"};
	case KeyKind::VPP: return {0, 10, false, "0 - 10 Vpp", "V", 1, "mV", 1e-3, "Vpp"};
	case KeyKind::OFFSET: return {-5, 5, true, "-5 V - +5 V", "V", 1, "mV", 1e-3, "V"};
	default: return {0.05, 3600, false, "0.05 s - 3600 s", "s", 1, "ms", 1e-3, "s"};
	}
}

static void show_hint(const std::string &text, bool error) {
	lv_label_set_text(hint_lbl, text.c_str());
	lv_obj_set_style_text_color(hint_lbl, col(error ? P->bad : P->muted), 0);
}

static void do_commit(double multiplier) {
	double v;
	std::string err;
	if (!entry->value(multiplier, &v, &err)) {
		show_hint(err, true);
		return;
	}
	int e = commit_fn(v);
	if (e) {
		show_hint(err_text(e), true);
		ui_refresh();
		return;
	}
	keypad_close();
	ui_refresh();
}

void keypad_close(bool now) {
	if (!modal) return;
	if (now) lv_obj_delete(modal);      // only from outside LVGL event callbacks (theme rebuild)
	else lv_obj_delete_async(modal);    // often called from one of its own buttons' click callbacks
	modal = nullptr;
	delete entry;
	entry = nullptr;
	commit_fn = nullptr;
}

void keypad_open(const char *title, KeyKind kind, double current, std::function<int(double)> commit) {
	keypad_close();
	KindInfo k = info(kind);
	entry = new KeyEntry(k.min, k.max, k.neg);
	entry->range_label = k.range;
	commit_fn = std::move(commit);

	modal = box(lv_layer_top(), 0, 0, 320, 240, &S.screen);
	lv_obj_add_flag(modal, LV_OBJ_FLAG_CLICKABLE);   // swallow touches meant for the page underneath
	lv_obj_t *t = label(modal, title, &S.lbl, &lv_font_montserrat_14);
	lv_obj_set_pos(t, 8, 8);
	lv_obj_t *cancel = button(modal, 272, 3, 44, 26, LV_SYMBOL_CLOSE, &lv_font_montserrat_14);
	on_click(cancel, [] { keypad_close(); });

	lv_obj_t *card = box(modal, 4, 32, 312, 50, &S.card);
	entry_lbl = label(card, "0", &S.text, &lv_font_montserrat_28);
	lv_obj_align(entry_lbl, LV_ALIGN_RIGHT_MID, -44, -2);
	lv_obj_t *unit = label(card, k.base, &S.unit, &lv_font_montserrat_14);
	lv_obj_align(unit, LV_ALIGN_RIGHT_MID, 0, 2);
	hint_lbl = label(modal, "", &S.muted, &lv_font_montserrat_12);
	lv_obj_set_pos(hint_lbl, 8, 84);
	char now[64];
	Reading r = kind == KeyKind::FREQ ? format_freq(current) : kind == KeyKind::VPP ? format_vpp(current)
	          : kind == KeyKind::OFFSET ? format_offset(current) : format_seconds(current);
	snprintf(now, sizeof now, "Now %s %s  |  %s", r.value.c_str(), r.unit.c_str(), k.range);
	show_hint(now, false);

	static const char *KEYS[16] = {"7", "8", "9", LV_SYMBOL_BACKSPACE, "4", "5", "6", "U1",
	                               "1", "2", "3", "U2", "+/-", "0", ".", "OK"};
	for (int i = 0; i < 16; i++) {
		int r_ = i / 4, c_ = i % 4;
		std::string key = KEYS[i];
		const char *text = key == "U1" ? k.u1 : key == "U2" ? k.u2 : KEYS[i];
		lv_obj_t *b = button(modal, 4 + c_ * 79, 100 + r_ * 35, 75, 32, text, &lv_font_montserrat_16);
		if (key == "OK") set_on(b, true);
		if (key == "+/-" && !k.neg) lv_obj_add_state(b, LV_STATE_DISABLED);
		double m1 = k.m1, m2 = k.m2;
		on_click(b, [key, m1, m2] {
			if (!entry) return;
			if (key == "OK") { do_commit(1); return; }
			if (key == "U1") { do_commit(m1); return; }
			if (key == "U2") { do_commit(m2); return; }
			char ch = key == LV_SYMBOL_BACKSPACE ? '<' : key == "+/-" ? '-' : key[0];
			entry->press(ch);
			lv_label_set_text(entry_lbl, entry->text().c_str());
		});
	}
}

}  // namespace ui
