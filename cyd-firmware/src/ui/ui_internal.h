// Shared pieces of the touch UI (styles, widgets, navigation). Not for use outside src/ui.
#pragma once
#include <lvgl.h>
#include <functional>
#include <string>
#include "instrument.h"
#include "themes.h"

namespace ui {

enum Page { HOME, SWEEP, PRESETS, SETTINGS, CALIB, PAGE_COUNT };

struct Styles {
	lv_style_t screen, card, lbl, text, muted, unit, btn, btn_pressed, btn_on, btn_disabled, badge, toast, line, line_on;
};

extern Instrument *inst;
extern const Palette *P;
extern Styles S;
extern lv_obj_t *pages[PAGE_COUNT];
extern bool avr_ok;
extern std::string avr_version;

lv_color_t col(uint32_t rgb);
void show_page(Page p);
lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, lv_style_t *style);   // plain container, not scrollable
lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, const char *text, const lv_font_t *font);
lv_obj_t *label(lv_obj_t *parent, const char *text, lv_style_t *style, const lv_font_t *font);
lv_obj_t *header(lv_obj_t *page, const char *title);   // back button + title; returns the header
void set_on(lv_obj_t *btn, bool on);                    // accent fill for a selected segment / active toggle
void on_click(lv_obj_t *obj, std::function<void()> fn);
void on_event(lv_obj_t *obj, lv_event_code_t code, std::function<void()> fn);
void report(int err);                                   // toast for a non-zero instrument result, then refresh
std::string err_text(int err);

// Tabular reading: one fixed-width cell per character.
struct ReadingWidget { lv_obj_t *box; lv_obj_t *cells[10]; lv_obj_t *unit; const lv_font_t *font; int cell_w, dot_w; };
void reading_create(ReadingWidget &r, lv_obj_t *parent, const lv_font_t *font, const lv_font_t *unit_font);
void reading_set(ReadingWidget &r, const std::string &value, const std::string &unit);

// Keypad (modal on the top layer).
enum class KeyKind { FREQ, VPP, OFFSET, SECONDS };
void keypad_open(const char *title, KeyKind kind, double current, std::function<int(double)> commit);
void keypad_close(bool now = false);

// Page builders and refreshers.
void home_build(lv_obj_t *page);
void home_refresh();
void home_status();
void sweep_build(lv_obj_t *page);
void sweep_refresh();
void presets_build(lv_obj_t *page);
void presets_refresh();
void settings_build(lv_obj_t *page);
void settings_refresh();
void updates_progress(int pct);
void calib_build(lv_obj_t *page);
void calib_start();
void calib_poll();
bool calib_active();

}  // namespace ui
