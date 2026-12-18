// Presets (*SAV/*RCL 0-9) in NVS, namespace "presets", one blob per slot.
#pragma once
#include "instrument.h"

class NvsStore : public Store {
public:
	bool load(int slot, State &s, uint8_t table[256]) override;
	bool save(int slot, const State &s, const uint8_t table[256]) override;
};
