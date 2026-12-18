// 3-point touch calibration: touch each target; raw readings are mapped to screen pixels by an affine fit.
#include <Arduino.h>
#include "../display.h"
#include "../ui_settings.h"
#include "touchcal.h"
#include "ui.h"
#include "ui_internal.h"

namespace ui {

static const int TARGETS[3][2] = {{32, 24}, {288, 120}, {160, 216}};
static lv_obj_t *target_h, *target_v, *target_ring, *msg;
static int step;
static int raw[3][2];
static bool wait_release;
static uint32_t last_poll;

static void place_target() {
	int x = TARGETS[step][0], y = TARGETS[step][1];
	lv_obj_set_pos(target_h, x - 12, y);
	lv_obj_set_pos(target_v, x, y - 12);
	lv_obj_set_pos(target_ring, x - 8, y - 8);
}

void calib_build(lv_obj_t *page) {
	target_h = box(page, 0, 0, 25, 1, nullptr);
	target_v = box(page, 0, 0, 1, 25, nullptr);
	target_ring = box(page, 0, 0, 17, 17, nullptr);
	lv_obj_t *parts[2] = {target_h, target_v};
	for (auto *o : parts) {
		lv_obj_set_style_bg_color(o, col(P->accent), 0);
		lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
	}
	lv_obj_set_style_radius(target_ring, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_border_color(target_ring, col(P->accent), 0);
	lv_obj_set_style_border_width(target_ring, 2, 0);
	msg = label(page, "", &S.text, &lv_font_montserrat_14);
	lv_obj_set_width(msg, 260);
	lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_align(msg, LV_ALIGN_CENTER, 0, -10);
}

bool calib_active() { return pages[CALIB] && !lv_obj_has_flag(pages[CALIB], LV_OBJ_FLAG_HIDDEN); }

void calib_start() {
	show_page(CALIB);
	step = 0;
	wait_release = true;   // the tap that opened this screen may still be down
	lv_label_set_text(msg, "Touch calibration\nTouch the centre of each target with a stylus (3 targets)");
	place_target();
}

void calib_poll() {
	uint32_t now = millis();
	if (now - last_poll < 30) return;
	last_poll = now;
	int rx, ry;
	bool down = display_raw_touch(&rx, &ry);
	if (wait_release) {
		if (!down) wait_release = false;
		return;
	}
	if (!down) return;
	raw[step][0] = rx;
	raw[step][1] = ry;
	wait_release = true;
	if (++step < 3) {
		place_target();
		return;
	}
	TouchCal c;
	if (!touchcal_solve(raw, TARGETS, &c)) {
		step = 0;
		place_target();
		lv_label_set_text(msg, "Those points did not make sense - try again, touching each target's centre");
		return;
	}
	settings_set_cal(c);
	display_set_cal(c);
	show_page(HOME);
	ui_toast("Touch calibrated", false);
}

}  // namespace ui
