#include "instrument.h"
#include <math.h>
#include <string.h>

using namespace proto;

namespace nominal {

// Amplitude pot: tap p, wiper fraction x = 1 - p/99 from R21's end; G = 50k(1-x) / (15k + 50k x)  (docs/decisions.md)
double gain(int p) {
	double x = 1.0 - p / 99.0;
	return 50.0 * (1.0 - x) / (15.0 + 50.0 * x);
}

int amp_tap(double g) {
	int best = 0;
	for (int p = 1; p <= 99; p++)
		if (fabs(gain(p) - g) < fabs(gain(best) - g)) best = p;
	return best;
}

// Offset pot: Voff = 2.55 V * q/99; output offset = G (2.5 - 2 Voff)
int off_tap(double g, double offset, bool *ok) {
	const int centre = (int)lround(99 * 1.25 / 2.55);
	if (g <= 0) {
		*ok = fabs(offset) < 1e-9;
		return centre;
	}
	double voff = 1.25 - offset / (2 * g);
	long q = lround(99 * voff / 2.55);
	*ok = q >= 0 && q <= 99;
	return *ok ? (int)q : centre;
}

uint32_t phase_inc(double hz, bool sync) {
	double v = hz * (sync ? 15 : 10) * 4294967296.0 / 16e6;
	if (v < 1) return 1;
	if (v > 4294967295.0) return 0xFFFFFFFFu;
	return (uint32_t)llround(v);
}

bool hs_settings(double hz, uint8_t *cs, uint16_t *ocr) {
	static const double N[] = {1, 8, 64, 256, 1024};
	const double lo = 16e6 / (2 * 1024 * 65536.0), hi = 16e6 / 2;
	if (!(hz >= lo && hz <= hi)) return false;
	for (int i = 0; i < 5; i++) {
		long o = lround(16e6 / (2 * N[i] * hz)) - 1;
		if (o >= 0 && o <= 65535) {
			*cs = (uint8_t)(i + 1);
			*ocr = (uint16_t)o;
			return true;
		}
	}
	return false;
}

}  // namespace nominal

static uint8_t wave_id(Wave w) { return (uint8_t)w; }   // SIN..NOIS = 0..6 as on the AVR

Instrument::Instrument(LinkFn link, Pots &pots, Store *store) : link_(std::move(link)), pots_(pots), store_(store) {
	memset(table_, 128, sizeof table_);
}

int Instrument::send(uint8_t cmd, const uint8_t *p, size_t n) {
	Reply r;
	return (link_(cmd, p, n, &r) == LINK_OK && r.status == ST_OK) ? 0 : -240;
}

int Instrument::send_inc(double hz, bool sync) {
	uint32_t inc = nominal::phase_inc(hz, sync);
	const uint8_t p[4] = {(uint8_t)inc, (uint8_t)(inc >> 8), (uint8_t)(inc >> 16), (uint8_t)(inc >> 24)};
	return send(CMD_SET_INC, p, 4);
}

int Instrument::send_wave(Wave w, const uint8_t *table) {
	if (w == Wave::USER) {
		for (int off = 0; off < 256; off += 64) {
			uint8_t p[65];
			p[0] = (uint8_t)off;
			memcpy(&p[1], &table[off], 64);
			if (int e = send(CMD_LOAD_TABLE, p, 65)) return e;
		}
		return 0;
	}
	const uint8_t id = wave_id(w);
	return send(CMD_SEL_WAVE, &id, 1);
}

// Safety order: never a moment with more gain or more offset than either the old or the new setting allows.
int Instrument::send_levels(double vpp, double offset) {
	int p = nominal::amp_tap(vpp / 5);
	bool ok;
	int q = nominal::off_tap(nominal::gain(p), offset, &ok);
	if (amp_pos() < 0 || off_pos() < 0)
		if (!pots_.home(Pots::AMPLITUDE)) return -240;
	if (p < amp_pos() && !pots_.set(Pots::AMPLITUDE, p)) return -240;
	if (!pots_.set(Pots::OFFSET, q)) return -240;
	if (p > amp_pos() && !pots_.set(Pots::AMPLITUDE, p)) return -240;
	return 0;
}

int Instrument::send_hs(bool on, double hz) {
	uint8_t cs = 0;
	uint16_t ocr = 0;
	if (on && !nominal::hs_settings(hz, &cs, &ocr)) return -222;
	const uint8_t p[3] = {cs, (uint8_t)ocr, (uint8_t)(ocr >> 8)};
	return send(CMD_SET_HS, p, 3);
}

int Instrument::send_run(bool output, bool sync) {
	if (output) {
		const uint8_t m = sync ? 1 : 0;
		return send(CMD_RUN, &m, 1);
	}
	const uint8_t idle = limits::IDLE_LEVEL;
	return send(CMD_STOP, &idle, 1);
}

static bool levels_ok(double vpp, double offset) {
	if (!(vpp >= 0 && vpp <= limits::VPP_MAX)) return false;
	if (fabs(offset) + vpp / 2 > limits::PEAK_MAX + 1e-9) return false;
	bool ok;
	nominal::off_tap(nominal::gain(nominal::amp_tap(vpp / 5)), offset, &ok);
	return ok;
}

static bool freq_ok(double hz) { return hz >= limits::FREQ_MIN && hz <= limits::FREQ_MAX; }

int Instrument::apply_all(const State &s, const uint8_t *table) {
	if (!freq_ok(s.freq) || !levels_ok(s.vpp, s.offset)) return -222;
	if (int e = send_run(false, false)) return e;
	if (int e = send_wave(s.wave, table)) return e;
	if (int e = send_hs(s.hs && !s.sync, s.hs_freq)) return e;
	if (int e = send_inc(s.sweep ? s.sw_start : s.freq, s.sync)) return e;
	if (int e = send_levels(s.vpp, s.offset)) return e;
	if (s.output)
		if (int e = send_run(true, s.sync)) return e;
	st_ = s;
	if (st_.sync) st_.hs = false;
	sweep_started_ = false;
	return 0;
}

int Instrument::begin() {
	pots_.home(Pots::AMPLITUDE);
	pots_.home(Pots::OFFSET);
	return apply_all(State(), table_);
}

int Instrument::set_freq(double hz) {
	if (!freq_ok(hz)) return -222;
	if (!st_.sweep)
		if (int e = send_inc(hz, st_.sync)) return e;
	st_.freq = hz;
	changed();
	return 0;
}

int Instrument::set_wave(Wave w) {
	if (int e = send_wave(w, table_)) return e;
	st_.wave = w;
	changed();
	return 0;
}

int Instrument::set_user(const uint8_t t[256]) {
	if (st_.wave == Wave::USER)
		if (int e = send_wave(Wave::USER, t)) return e;
	memcpy(table_, t, sizeof table_);
	changed();
	return 0;
}

int Instrument::set_levels(double vpp, double offset) {
	if (!levels_ok(vpp, offset)) return -222;
	if (int e = send_levels(vpp, offset)) return e;
	st_.vpp = vpp;
	st_.offset = offset;
	changed();
	return 0;
}

int Instrument::set_output(bool on) {
	if (int e = send_run(on, st_.sync)) return e;
	st_.output = on;
	changed();
	return 0;
}

int Instrument::set_sync(bool on) {
	if (on) {
		if (int e = send_hs(false, 0)) return e;   // PD5 back to the loop
		st_.hs = false;
	}
	if (!st_.sweep)
		if (int e = send_inc(st_.freq, on)) return e;
	if (st_.output)
		if (int e = send_run(true, on)) return e;
	st_.sync = on;
	changed();
	return 0;
}

int Instrument::set_hs(bool on) {
	uint8_t cs;
	uint16_t ocr;
	if (on && !nominal::hs_settings(st_.hs_freq, &cs, &ocr)) return -222;
	if (on && st_.sync) {
		if (!st_.sweep)
			if (int e = send_inc(st_.freq, false)) return e;
		if (st_.output)
			if (int e = send_run(true, false)) return e;
		st_.sync = false;
	}
	if (int e = send_hs(on, st_.hs_freq)) return e;
	st_.hs = on;
	changed();
	return 0;
}

int Instrument::set_hs_freq(double hz) {
	uint8_t cs;
	uint16_t ocr;
	if (!nominal::hs_settings(hz, &cs, &ocr)) return -222;
	if (st_.hs)
		if (int e = send_hs(true, hz)) return e;
	st_.hs_freq = hz;
	changed();
	return 0;
}

int Instrument::set_sweep_params(double start, double stop, double time_s, bool log) {
	if (!freq_ok(start) || !freq_ok(stop)) return -222;
	if (!(time_s >= limits::SWEEP_TIME_MIN && time_s <= limits::SWEEP_TIME_MAX)) return -222;
	st_.sw_start = start;
	st_.sw_stop = stop;
	st_.sw_time = time_s;
	st_.sw_log = log;
	sweep_started_ = false;
	changed();
	return 0;
}

int Instrument::set_sweep(bool on) {
	if (!on && st_.sweep)
		if (int e = send_inc(st_.freq, st_.sync)) return e;
	st_.sweep = on;
	sweep_started_ = false;
	changed();
	return 0;
}

double Instrument::sweep_freq(uint32_t elapsed_ms) const {
	double t = elapsed_ms / (st_.sw_time * 1000.0);
	if (st_.sw_log) return st_.sw_start * pow(st_.sw_stop / st_.sw_start, t);
	return st_.sw_start + (st_.sw_stop - st_.sw_start) * t;
}

void Instrument::tick(uint32_t now) {
	if (!st_.sweep) return;
	if (!sweep_started_) {
		sweep_started_ = true;
		sweep_t0_ = now;
	} else if (now - last_step_ < limits::SWEEP_STEP_MS) {
		return;
	}
	uint32_t period = (uint32_t)lround(st_.sw_time * 1000.0);
	if (period == 0) period = 1;
	if (send_inc(sweep_freq((now - sweep_t0_) % period), st_.sync)) tick_errors_++;
	last_step_ = now;
}

int Instrument::reset() {
	if (int e = apply_all(State(), table_)) return e;
	changed();
	return 0;
}

int Instrument::save(int slot) {
	if (slot < 0 || slot >= limits::PRESETS || !store_) return -224;
	return store_->save(slot, st_, table_) ? 0 : -224;
}

int Instrument::recall(int slot) {
	if (slot < 0 || slot >= limits::PRESETS || !store_) return -224;
	State s;
	uint8_t t[256];
	if (!store_->load(slot, s, t)) return -224;
	if (int e = apply_all(s, t)) return e;
	memcpy(table_, t, sizeof table_);
	changed();
	return 0;
}

bool Instrument::peek(int slot, State &s) const {
	if (slot < 0 || slot >= limits::PRESETS || !store_) return false;
	uint8_t t[256];
	return store_->load(slot, s, t);
}
