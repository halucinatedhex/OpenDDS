// X9C pot position tracking. The ATmega16 steps the pots (POT_STEP); the CYD decides every position.
// The X9C has no readback, so positions are tracked here. A pot's position is unknown (-1) at start and after
// any failed step; the next set() then homes it first by stepping down 100, which lowers gain or offset (the safe
// direction). POT_STEP is never retried: a lost reply could mean the steps already happened.
#pragma once
#include <functional>
#include "proto.h"

using LinkFn = std::function<proto::LinkErr(uint8_t cmd, const uint8_t *payload, size_t n, proto::Reply *r)>;

class Pots {
public:
	static constexpr int AMPLITUDE = 0;
	static constexpr int OFFSET = 1;
	static constexpr int MAX_POS = 99;

	explicit Pots(LinkFn fn);
	bool set(int pot, int pos);    // false on a bad argument (nothing sent) or a failed step
	bool home(int pot);
	int pos(int pot) const;        // -1 when unknown

private:
	bool step(int pot, int dir, int count);
	LinkFn fn_;
	int pos_[2];
};
