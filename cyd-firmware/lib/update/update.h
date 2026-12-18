// Updates (OpenOWON's strategy): the release manifest, version comparison, where files come from, and the
// check of a download against the manifest's size and SHA-256. Pure C++, host-tested (test_update).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include "sha256.h"

namespace upd {

constexpr size_t BODY_MAX = 4096;          // a manifest is smaller; anything longer is refused
constexpr size_t MAN_URL_MAX = 200;
constexpr size_t FILE_NAME_MAX = 63;
constexpr uint32_t CYD_MAX = 0x1E0000;     // an OTA slot
constexpr uint32_t AVR_MAX = 14336 - 64;   // the AVR app area less the trailer chunk
const char *const MANIFEST_NAME = "cyd-dds-release.json";

struct File {
	bool ok = false;   // present, with a good name, size and sha256
	std::string name, sha256;
	uint32_t size = 0;
};

struct Manifest {
	std::string version, tag, date, notes, avr_version;
	File cyd, avr;
};

// false, and why in words, if it isn't a format-1 manifest with a readable version and tag. A file with a bad
// name, size or sha256 is left out (ok false) like a missing one; unknown keys and other parts are ignored.
bool parse(const std::string &json, Manifest *m, std::string *why);
bool name_ok(const std::string &s);        // ^[A-Za-z0-9._-]+$, <= FILE_NAME_MAX, not "." or ".."

struct Ver {
	unsigned x = 0, y = 0, z = 0;
	bool pre = false;   // -rcN or -dev
	unsigned rc = 0;    // -dev counts as rc 0
};
bool ver(const std::string &s, Ver *v);    // "x.y.z", "x.y.z-rcN", "x.y.z-dev", optional leading 'v'
int ver_cmp(const Ver &a, const Ver &b);   // <0, 0, >0
bool newer(const std::string &latest, const std::string &ours);   // unreadable: never newer

bool url_ok(const std::string &u);         // "" or http(s)://..., printable, no quotes, spaces or <>
// The manifest to fetch: the developer's URL if set, else the GitHub default for repo ("owner/name"); "" if neither.
std::string manifest_url(const std::string &dev_url, const std::string &repo);
// Where a file comes from: beside a developer's manifest, else the release's download folder.
bool file_url(const std::string &dev_url, const std::string &repo, const std::string &tag, const std::string &name,
              std::string *out);

struct Offer {
	bool cyd = false, avr = false;
};
// cyd: newer than cyd_ver. avr: avr_version differs from avr_ver (the AVR's PING; "" = not answering: no offer).
Offer offer(const Manifest &m, const std::string &cyd_ver, const std::string &avr_ver);

// A file on its way down: never more than the manifest's size; good only if size and SHA-256 both match.
// Is there memory to start a check or a download? mbedTLS's two 16 KB record buffers come from one block each
// and its handshake needs more beside them; a fragmented heap can have plenty free and still no such block.
constexpr size_t TLS_NEED = 40 * 1024;   // the largest free block an HTTPS session needs (bench: CYD, core 3.x)
bool room(bool tls, size_t largest_block, size_t buf, std::string *why);
bool url_tls(const std::string &url);

class Download {
public:
	void begin(const File &f);
	bool length_ok(long content_length, std::string *why) const;   // -1 = unknown, fine
	bool feed(const uint8_t *b, size_t n);                           // false: more than its size
	bool end(std::string *why);
	uint32_t got() const { return got_; }
	uint32_t size() const { return size_; }

private:
	uint32_t size_ = 0, got_ = 0;
	bool over_ = false;
	std::string sha_;
	Sha256 h_;
};

}  // namespace upd
