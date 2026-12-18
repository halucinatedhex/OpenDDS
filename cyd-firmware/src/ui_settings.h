// Touch UI settings in NVS (namespace "ui"): theme index, backlight percent, touch calibration.
#pragma once
#include "touchcal.h"

int settings_theme();                   // 0 (BENCH) if unset
void settings_set_theme(int index);
int settings_brightness();              // 80 if unset
void settings_set_brightness(int percent);
bool settings_cal(TouchCal *c);         // false if none stored (or a stale blob)
void settings_set_cal(const TouchCal &c);
void settings_clear_cal();
