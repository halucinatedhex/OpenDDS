// Display (TFT_eSPI + LVGL), XPT2046 touch on its own SPI bus, backlight PWM, and the test hooks
// (injected touches, screen capture).
#pragma once
#include <Print.h>
#include "touchcal.h"

void display_begin();
void display_poll();                            // lv_timer_handler and injected-touch expiry; call from loop()
void display_inject(int x, int y, uint32_t ms); // a press at screen x,y for ms
void display_set_cal(const TouchCal &c);
void display_touch_enable(bool on);         // off: real touches are not passed to LVGL (calibration)
bool display_raw_touch(int *rx, int *ry);       // averaged raw reading while pressed
void display_backlight(int percent);
void display_stream_screen(Print &out);         // "#6153600" + 240 rows x 320 px RGB565 big-endian
