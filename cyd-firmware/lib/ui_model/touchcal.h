// 3-point touch calibration: an affine map from raw XPT2046 readings to screen pixels.
#pragma once

struct TouchCal {
	float a, b, c, d, e, f;   // sx = a*rx + b*ry + c ; sy = d*rx + e*ry + f
};

constexpr int SCREEN_W = 320, SCREEN_H = 240;

bool touchcal_solve(const int raw[3][2], const int screen[3][2], TouchCal *out);   // false if degenerate or implausible
void touchcal_apply(const TouchCal &c, int rx, int ry, int *sx, int *sy);          // clamped to the screen
TouchCal touchcal_default();   // typical CYD: raw x 200..3700 -> 0..319, raw y 240..3800 -> 0..239
