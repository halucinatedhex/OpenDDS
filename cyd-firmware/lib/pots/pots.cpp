#include "pots.h"
#include <utility>

using namespace proto;

Pots::Pots(LinkFn fn) : fn_(std::move(fn)), pos_{-1, -1} {}

int Pots::pos(int pot) const { return (pot == AMPLITUDE || pot == OFFSET) ? pos_[pot] : -1; }

// One POT_STEP exchange, never retried. Any failure leaves the position unknown.
bool Pots::step(int pot, int dir, int count) {
	const uint8_t p[3] = {(uint8_t)pot, (uint8_t)dir, (uint8_t)count};
	Reply r;
	if (fn_(CMD_POT_STEP, p, 3, &r) != LINK_OK || r.status != ST_OK) {
		pos_[pot] = -1;
		return false;
	}
	return true;
}

bool Pots::home(int pot) {
	if (pot != AMPLITUDE && pot != OFFSET) return false;
	if (!step(pot, 0, 100)) return false;   // 100 > 99 steps: lands at 0 from anywhere
	pos_[pot] = 0;
	return true;
}

bool Pots::set(int pot, int target) {
	if ((pot != AMPLITUDE && pot != OFFSET) || target < 0 || target > MAX_POS) return false;
	if (pos_[pot] < 0 && !home(pot)) return false;
	int diff = target - pos_[pot];
	if (diff == 0) return true;
	if (!step(pot, diff > 0 ? 1 : 0, diff > 0 ? diff : -diff)) return false;
	pos_[pot] = target;
	return true;
}
