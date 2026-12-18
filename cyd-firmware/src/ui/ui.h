// The LVGL touch UI. Acts only through the Instrument; called only from loop().
#pragma once
#include <stdint.h>
#include <string>
#include "instrument.h"

void ui_begin(Instrument &inst);       // builds the screens for the stored theme; calibration first if none stored
void ui_refresh();                     // redraw values from inst.state(); call on every change event
void ui_tick(uint32_t now);            // status dots, toast expiry, calibration polling; call every loop
void ui_set_theme(int index);          // rebuilds the screens (closes any keypad)
void ui_set_avr(bool ok, const std::string &version);
void ui_calibration_cancel();          // leave the calibration screen (DIAG:TOUCHCAL DEFAULT)
void ui_toast(const std::string &text, bool error);
void ui_update_changed();              // the updater's phase changed (Settings row; a failure shows as a toast)
void ui_update_progress(int pct);      // during a blocking install: redraw only, touch off
