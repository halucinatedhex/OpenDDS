// SHA-256 (FIPS 180-4), portable, for checking downloads on the device and in host tests.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

class Sha256 {
public:
	Sha256() { reset(); }
	void reset();
	void update(const uint8_t *data, size_t n);
	void finish(uint8_t out[32]);
	std::string hex();   // finishes; lower-case hex

private:
	void block(const uint8_t *p);
	uint32_t h_[8];
	uint8_t buf_[64];
	size_t used_;
	uint64_t total_;
};
