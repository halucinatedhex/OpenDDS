#include "display.h"
#include <Arduino.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <lvgl.h>

namespace {

constexpr int TOUCH_CLK = 25, TOUCH_MOSI = 32, TOUCH_MISO = 39, TOUCH_CS = 33;
constexpr int Z_THRESHOLD = 400;
constexpr int BACKLIGHT = 21;
constexpr int DRAW_ROWS = 20;

TFT_eSPI tft;
SPIClass touch_spi(VSPI);
lv_display_t *disp;
uint16_t draw_buf[320 * DRAW_ROWS];
TouchCal cal = touchcal_default();
struct { bool active; int x, y; uint32_t until; bool release_pending; } inj;
bool touch_on = true;

void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
	uint32_t w = (uint32_t)(a->x2 - a->x1 + 1), h = (uint32_t)(a->y2 - a->y1 + 1);
	tft.startWrite();
	tft.setAddrWindow(a->x1, a->y1, w, h);
	tft.pushColors((uint16_t *)px, w * h, true);
	tft.endWrite();
	lv_display_flush_ready(d);
}

// One XPT2046 sample (after Paul Stoffregen's XPT2046_Touchscreen): true with raw x,y when pressed.
bool touch_sample(int *rx, int *ry) {
	int16_t d[6];
	touch_spi.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
	digitalWrite(TOUCH_CS, LOW);
	touch_spi.transfer(0xB1);
	int16_t z1 = touch_spi.transfer16(0xC1) >> 3;
	int z = z1 + 4095;
	int16_t z2 = touch_spi.transfer16(0x91) >> 3;
	z -= z2;
	bool down = z >= Z_THRESHOLD;
	if (down) {
		touch_spi.transfer16(0x91);   // first conversion is noisy
		d[0] = touch_spi.transfer16(0xD1) >> 3;
		d[1] = touch_spi.transfer16(0x91) >> 3;
		d[2] = touch_spi.transfer16(0xD1) >> 3;
		d[3] = touch_spi.transfer16(0x91) >> 3;
	}
	d[4] = touch_spi.transfer16(0xD0) >> 3;   // power down
	d[5] = touch_spi.transfer16(0) >> 3;
	digitalWrite(TOUCH_CS, HIGH);
	touch_spi.endTransaction();
	if (!down) return false;
	*rx = (d[0] + d[2] + d[4]) / 3;
	*ry = (d[1] + d[3] + d[5]) / 3;
	return true;
}

void read_cb(lv_indev_t *, lv_indev_data_t *data) {
	if (inj.active) {
		data->point.x = (int32_t)inj.x;
		data->point.y = (int32_t)inj.y;
		if ((int32_t)(millis() - inj.until) < 0) {
			data->state = LV_INDEV_STATE_PRESSED;
		} else {
			data->state = LV_INDEV_STATE_RELEASED;
			inj.active = false;
		}
		return;
	}
	int rx, ry;
	if (touch_on && touch_sample(&rx, &ry)) {
		int sx, sy;
		touchcal_apply(cal, rx, ry, &sx, &sy);
		data->point.x = sx;
		data->point.y = sy;
		data->state = LV_INDEV_STATE_PRESSED;
	} else {
		data->state = LV_INDEV_STATE_RELEASED;
	}
}

uint32_t tick_cb() { return millis(); }

}  // namespace

void display_begin() {
	tft.init();
	tft.setRotation(1);
	tft.fillScreen(TFT_BLACK);
	ledcAttach(BACKLIGHT, 5000, 8);
	display_backlight(80);

	pinMode(TOUCH_CS, OUTPUT);
	digitalWrite(TOUCH_CS, HIGH);
	touch_spi.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);

	lv_init();
	lv_tick_set_cb(tick_cb);
	disp = lv_display_create(320, 240);
	lv_display_set_flush_cb(disp, flush_cb);
	lv_display_set_buffers(disp, draw_buf, nullptr, sizeof draw_buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
	lv_indev_t *in = lv_indev_create();
	lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
	lv_indev_set_read_cb(in, read_cb);
}

void display_poll() { lv_timer_handler(); }

void display_inject(int x, int y, uint32_t ms) {
	inj.x = x < 0 ? 0 : x > 319 ? 319 : x;
	inj.y = y < 0 ? 0 : y > 239 ? 239 : y;
	inj.until = millis() + ms;
	inj.active = true;
}

void display_set_cal(const TouchCal &c) { cal = c; }

void display_touch_enable(bool on) { touch_on = on; }

bool display_raw_touch(int *rx, int *ry) {
	long sx = 0, sy = 0;
	int n = 0;
	for (int i = 0; i < 8; i++) {
		int x, y;
		if (touch_sample(&x, &y)) { sx += x; sy += y; n++; }
		delay(2);
	}
	if (n < 6) return false;   // not held steadily
	*rx = (int)(sx / n);
	*ry = (int)(sy / n);
	return true;
}

void display_backlight(int percent) {
	if (percent < 0) percent = 0;
	if (percent > 100) percent = 100;
	ledcWrite(BACKLIGHT, (uint32_t)(percent * 255 / 100));
}

void display_stream_screen(Print &out) {
	static uint16_t row[320];
	out.print("#6153600");
	uint8_t be[640];
	for (int y = 0; y < 240; y++) {
		tft.readRect(0, y, 320, 1, row);
		for (int x = 0; x < 320; x++) {   // readRect stores pixels byte-swapped (pushRect order): low byte = high half
			be[2 * x] = (uint8_t)row[x];
			be[2 * x + 1] = (uint8_t)(row[x] >> 8);
		}
		out.write(be, sizeof be);
	}
	out.print("\n");
}
