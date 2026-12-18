#include "store_nvs.h"
#include <Preferences.h>
#include <string.h>

namespace {
constexpr uint8_t BLOB_VERSION = 1;   // bump when State changes layout
struct Blob {
	uint8_t version;
	State state;
	uint8_t table[256];
};
void key(int slot, char *k) { k[0] = 'p'; k[1] = (char)('0' + slot); k[2] = 0; }
}

bool NvsStore::load(int slot, State &s, uint8_t table[256]) {
	Preferences p;
	if (!p.begin("presets", true)) return false;
	char k[3];
	key(slot, k);
	Blob b;
	size_t n = p.getBytes(k, &b, sizeof b);
	p.end();
	if (n != sizeof b || b.version != BLOB_VERSION) return false;
	s = b.state;
	memcpy(table, b.table, 256);
	return true;
}

bool NvsStore::save(int slot, const State &s, const uint8_t table[256]) {
	Preferences p;
	if (!p.begin("presets", false)) return false;
	char k[3];
	key(slot, k);
	Blob b;
	memset(&b, 0, sizeof b);
	b.version = BLOB_VERSION;
	b.state = s;
	memcpy(b.table, table, 256);
	size_t n = p.putBytes(k, &b, sizeof b);
	p.end();
	return n == sizeof b;
}
