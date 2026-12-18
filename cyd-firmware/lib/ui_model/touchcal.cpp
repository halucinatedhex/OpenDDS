#include "touchcal.h"
#include <math.h>

bool touchcal_solve(const int raw[3][2], const int screen[3][2], TouchCal *out) {
	double x1 = raw[0][0], y1 = raw[0][1], x2 = raw[1][0], y2 = raw[1][1], x3 = raw[2][0], y3 = raw[2][1];
	double det = x1 * (y2 - y3) - y1 * (x2 - x3) + (x2 * y3 - x3 * y2);
	if (fabs(det) < 1e4) return false;   // collinear or repeated points (raw units are ~0..4095)
	for (int k = 0; k < 2; k++) {
		double s1 = screen[0][k], s2 = screen[1][k], s3 = screen[2][k];
		double a = (s1 * (y2 - y3) - y1 * (s2 - s3) + (s2 * y3 - s3 * y2)) / det;
		double b = (x1 * (s2 - s3) - s1 * (x2 - x3) + (x2 * s3 - x3 * s2)) / det;
		double c = (x1 * (y2 * s3 - y3 * s2) - y1 * (x2 * s3 - x3 * s2) + s1 * (x2 * y3 - x3 * y2)) / det;
		if (k == 0) { out->a = (float)a; out->b = (float)b; out->c = (float)c; }
		else { out->d = (float)a; out->e = (float)b; out->f = (float)c; }
	}
	// Plausibility: this panel maps ~3500 raw units onto 320 px and ~3560 onto 240 px (about 0.09 and 0.07 px per
	// unit), with the two axes roughly perpendicular. A sloppy tap gives a fit far from that, and storing it could
	// make the screen untouchable, including the Calibrate button.
	double sx = hypot(out->a, out->b), sy = hypot(out->d, out->e);
	if (sx < 0.03 || sx > 0.3 || sy < 0.03 || sy > 0.3) return false;
	double cosang = fabs(out->a * out->d + out->b * out->e) / (sx * sy);
	if (cosang > 0.3) return false;
	return true;
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void touchcal_apply(const TouchCal &c, int rx, int ry, int *sx, int *sy) {
	*sx = clamp((int)lroundf(c.a * rx + c.b * ry + c.c), 0, SCREEN_W - 1);
	*sy = clamp((int)lroundf(c.d * rx + c.e * ry + c.f), 0, SCREEN_H - 1);
}

TouchCal touchcal_default() {
	TouchCal c;
	c.a = 319.0f / 3500.0f; c.b = 0; c.c = -200.0f * c.a;
	c.d = 0; c.e = 239.0f / 3560.0f; c.f = -240.0f * c.e;
	return c;
}
