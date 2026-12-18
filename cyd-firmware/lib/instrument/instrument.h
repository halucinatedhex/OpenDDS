// The instrument model: owns all generator state, validates it, maps volts to pot taps (nominal model until
// phase 2), keeps the pot safety order, and drives the ATmega16 through the link. Host-tested (test_instrument).
// Not thread-safe: call it from one task only.
#pragma once
#include <stdint.h>
#include <functional>
#include "pots.h"
#include "proto.h"

enum class Wave : uint8_t { SIN, SQU, TRI, RAMP, NRAMP, ECG, NOIS, USER };

struct State {
	double freq = 1000;
	Wave wave = Wave::SIN;
	double vpp = 1.0, offset = 0.0;
	bool output = false;
	bool sync = false;
	bool hs = false;
	double hs_freq = 1000;
	bool sweep = false;
	double sw_start = 100, sw_stop = 10000, sw_time = 1.0;
	bool sw_log = false;
};

struct Store {
	virtual bool load(int slot, State &s, uint8_t table[256]) = 0;
	virtual bool save(int slot, const State &s, const uint8_t table[256]) = 0;
	virtual ~Store() = default;
};

namespace limits {
constexpr double FREQ_MIN = 0.01, FREQ_MAX = 250000;
constexpr double VPP_MAX = 10, PEAK_MAX = 5;
constexpr double SWEEP_TIME_MIN = 0.05, SWEEP_TIME_MAX = 3600;
constexpr uint32_t SWEEP_STEP_MS = 20;
constexpr uint8_t IDLE_LEVEL = 128;
constexpr int PRESETS = 10;
}

namespace nominal {
double gain(int amp_tap);                         // G at tap p (0..99)
int amp_tap(double g);                            // tap whose G is nearest
int off_tap(double g, double offset, bool *ok);   // offset-pot tap for output offset at gain g
uint32_t phase_inc(double hz, bool sync);         // 10 or 15 cycles per sample
bool hs_settings(double hz, uint8_t *cs, uint16_t *ocr);
}

class Instrument {
public:
	Instrument(LinkFn link, Pots &pots, Store *store);
	int begin();
	int set_freq(double hz);
	int set_wave(Wave w);
	int set_user(const uint8_t t[256]);
	int set_levels(double vpp, double offset);
	int set_vpp(double v) { return set_levels(v, st_.offset); }
	int set_offset(double v) { return set_levels(st_.vpp, v); }
	int set_output(bool on);
	int set_sync(bool on);
	int set_hs(bool on);
	int set_hs_freq(double hz);
	int set_sweep(bool on);
	int set_sweep_params(double start, double stop, double time_s, bool log);
	int reset();
	int save(int slot);
	int recall(int slot);
	bool peek(int slot, State &s) const;   // read a preset without applying it (no link traffic)
	void tick(uint32_t now_ms);
	const State &state() const { return st_; }
	const uint8_t *user_table() const { return table_; }
	int amp_pos() const { return pots_.pos(Pots::AMPLITUDE); }
	int off_pos() const { return pots_.pos(Pots::OFFSET); }
	unsigned tick_errors() const { return tick_errors_; }
	std::function<void()> on_change;

private:
	int send(uint8_t cmd, const uint8_t *p, size_t n);
	int send_inc(double hz, bool sync);
	int send_wave(Wave w, const uint8_t *table);
	int send_levels(double vpp, double offset);
	int send_hs(bool on, double hz);
	int send_run(bool output, bool sync);
	int apply_all(const State &s, const uint8_t *table);
	double sweep_freq(uint32_t elapsed_ms) const;
	void changed() { if (on_change) on_change(); }

	LinkFn link_;
	Pots &pots_;
	Store *store_;
	State st_;
	uint8_t table_[256];
	bool sweep_started_ = false;
	uint32_t sweep_t0_ = 0, last_step_ = 0;
	unsigned tick_errors_ = 0;
};
