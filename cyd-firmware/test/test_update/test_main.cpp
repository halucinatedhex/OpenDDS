#include <unity.h>
#include <string>
#include "update.h"

using namespace upd;

void setUp() {}
void tearDown() {}

static const char *SHA_A = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";   // "abc"
static const char *SHA_E = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";   // ""

static std::string manifest(const std::string &files, const std::string &extra = "") {
	return "{\"format\":1,\"version\":\"0.6.0\",\"tag\":\"v0.6.0\",\"date\":\"2027-01-02\","
	       "\"notes\":\"https://example.com/n\",\"avr_version\":\"0.2\"," + extra + "\"files\":[" + files + "]}";
}
static std::string file(const char *name, const char *part, unsigned size, const char *sha) {
	return std::string("{\"name\":\"") + name + "\",\"size\":" + std::to_string(size) + ",\"sha256\":\"" + sha +
	       "\",\"part\":\"" + part + "\"}";
}

static void test_sha256() {
	Sha256 h;
	h.update((const uint8_t *)"abc", 3);
	TEST_ASSERT_EQUAL_STRING(SHA_A, h.hex().c_str());
	Sha256 e;
	TEST_ASSERT_EQUAL_STRING(SHA_E, e.hex().c_str());
	// across block boundaries, fed in pieces
	Sha256 l;
	std::string m(1000, 'a');
	for (size_t i = 0; i < m.size(); i += 7) l.update((const uint8_t *)m.data() + i, std::min<size_t>(7, m.size() - i));
	TEST_ASSERT_EQUAL_STRING("41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3", l.hex().c_str());
}

static void test_parse_good() {
	Manifest m;
	std::string why;
	std::string j = manifest(file("cyd-update.bin", "cyd", 1500000, SHA_A) + "," +
	                         file("avr-firmware.bin", "avr", 4300, SHA_E) + "," +
	                         file("cyd-full.bin", "cyd-full", 1600000, SHA_A), "\"unknown\":{\"a\":[1,2]},");
	TEST_ASSERT_TRUE_MESSAGE(parse(j, &m, &why), why.c_str());
	TEST_ASSERT_EQUAL_STRING("0.6.0", m.version.c_str());
	TEST_ASSERT_EQUAL_STRING("v0.6.0", m.tag.c_str());
	TEST_ASSERT_EQUAL_STRING("0.2", m.avr_version.c_str());
	TEST_ASSERT_TRUE(m.cyd.ok);
	TEST_ASSERT_EQUAL(1500000, m.cyd.size);
	TEST_ASSERT_EQUAL_STRING("cyd-update.bin", m.cyd.name.c_str());
	TEST_ASSERT_TRUE(m.avr.ok);
	TEST_ASSERT_EQUAL_STRING(SHA_E, m.avr.sha256.c_str());
}

static void test_parse_refusals() {
	Manifest m;
	std::string why;
	TEST_ASSERT_FALSE(parse("not json", &m, &why));
	TEST_ASSERT_TRUE(why.size() > 0);
	std::string j = manifest(file("cyd-update.bin", "cyd", 10, SHA_A));
	std::string f2 = j;
	f2.replace(f2.find("\"format\":1"), 10, "\"format\":2");
	TEST_ASSERT_FALSE(parse(f2, &m, &why));
	std::string nov = j;
	nov.replace(nov.find("\"version\":\"0.6.0\""), 17, "\"version\":\"six\"");
	TEST_ASSERT_FALSE(parse(nov, &m, &why));
	TEST_ASSERT_FALSE(parse(j + std::string(BODY_MAX, ' '), &m, &why));
	std::string deep = manifest(file("cyd-update.bin", "cyd", 10, SHA_A), "\"x\":[[[[[[1]]]]]],");
	TEST_ASSERT_FALSE(parse(deep, &m, &why));
	std::string badtag = j;
	badtag.replace(badtag.find("\"tag\":\"v0.6.0\""), 14, "\"tag\":\"../x\"");
	TEST_ASSERT_FALSE(parse(badtag, &m, &why));
}

static void test_bad_files_left_out() {
	Manifest m;
	std::string why;
	const char *names[] = {"../x", "a/b", ".", "..", "a b", ""};
	for (const char *n : names) {
		TEST_ASSERT_TRUE(parse(manifest(file(n, "cyd", 10, SHA_A)), &m, &why));
		TEST_ASSERT_FALSE_MESSAGE(m.cyd.ok, n);
	}
	TEST_ASSERT_TRUE(parse(manifest(file("c.bin", "cyd", 0, SHA_A)), &m, &why));
	TEST_ASSERT_FALSE(m.cyd.ok);
	TEST_ASSERT_TRUE(parse(manifest(file("c.bin", "cyd", CYD_MAX + 1, SHA_A)), &m, &why));
	TEST_ASSERT_FALSE(m.cyd.ok);
	TEST_ASSERT_TRUE(parse(manifest(file("a.bin", "avr", AVR_MAX + 1, SHA_A)), &m, &why));
	TEST_ASSERT_FALSE(m.avr.ok);
	std::string sha63(SHA_A);
	sha63.pop_back();
	TEST_ASSERT_TRUE(parse(manifest(file("c.bin", "cyd", 10, sha63.c_str())), &m, &why));
	TEST_ASSERT_FALSE(m.cyd.ok);
	std::string shax(SHA_A);
	shax[5] = 'g';
	TEST_ASSERT_TRUE(parse(manifest(file("c.bin", "cyd", 10, shax.c_str())), &m, &why));
	TEST_ASSERT_FALSE(m.cyd.ok);
	TEST_ASSERT_TRUE(parse(manifest(file("c.bin", "cyd", 10, SHA_A) + "," + file("d.bin", "avr", 99999999, SHA_A)), &m, &why));
	TEST_ASSERT_TRUE(m.cyd.ok);   // the rest still parses
	TEST_ASSERT_FALSE(m.avr.ok);
}

static void test_versions() {
	TEST_ASSERT_TRUE(newer("0.5.0", "0.4.9"));
	TEST_ASSERT_TRUE(newer("0.5.0", "0.5.0-rc3"));
	TEST_ASSERT_TRUE(newer("0.5.0-rc3", "0.5.0-rc2"));
	TEST_ASSERT_FALSE(newer("0.5.0-rc2", "0.5.0-rc3"));
	TEST_ASSERT_FALSE(newer("0.5.0", "0.5.0"));
	TEST_ASSERT_TRUE(newer("v0.5.0", "0.4.0"));
	TEST_ASSERT_TRUE(newer("0.5.0", "0.5.0-dev"));
	TEST_ASSERT_TRUE(newer("0.5.0-rc1", "0.5.0-dev"));
	TEST_ASSERT_TRUE(newer("0.10.0", "0.9.9"));
	TEST_ASSERT_FALSE(newer("0.5", "0.4.0"));
	TEST_ASSERT_FALSE(newer("x.y.z", "0.4.0"));
	TEST_ASSERT_FALSE(newer("1.0.0", "garbage"));
	TEST_ASSERT_FALSE(newer("99999999999.0.0", "0.1.0"));
	Ver v;
	TEST_ASSERT_FALSE(ver("1.2.3-beta", &v));
	TEST_ASSERT_FALSE(ver("1.2.3 ", &v));
}

static void test_urls() {
	TEST_ASSERT_TRUE(url_ok(""));
	TEST_ASSERT_TRUE(url_ok("http://192.168.1.2:8000/rel/m.json"));
	TEST_ASSERT_TRUE(url_ok("https://example.com/x.json"));
	TEST_ASSERT_FALSE(url_ok("ftp://x/y"));
	TEST_ASSERT_FALSE(url_ok("http://x/\"y"));
	TEST_ASSERT_FALSE(url_ok("http://x/ y"));
	TEST_ASSERT_FALSE(url_ok("http://x/<y>"));
	TEST_ASSERT_FALSE(url_ok("http://" + std::string(MAN_URL_MAX, 'a')));
	TEST_ASSERT_EQUAL_STRING("", manifest_url("", "").c_str());
	TEST_ASSERT_EQUAL_STRING("https://github.com/me/cyd-dds/releases/latest/download/cyd-dds-release.json",
	                         manifest_url("", "me/cyd-dds").c_str());
	TEST_ASSERT_EQUAL_STRING("http://h/m.json", manifest_url("http://h/m.json", "me/cyd-dds").c_str());
	std::string u;
	TEST_ASSERT_TRUE(file_url("", "me/cyd-dds", "v0.6.0", "cyd-update.bin", &u));
	TEST_ASSERT_EQUAL_STRING("https://github.com/me/cyd-dds/releases/download/v0.6.0/cyd-update.bin", u.c_str());
	TEST_ASSERT_TRUE(file_url("http://192.168.1.2:8000/rel/m.json", "me/cyd-dds", "v0.6.0", "cyd-update.bin", &u));
	TEST_ASSERT_EQUAL_STRING("http://192.168.1.2:8000/rel/cyd-update.bin", u.c_str());
	TEST_ASSERT_FALSE(file_url("", "me/cyd-dds", "v0.6.0", "../x", &u));
	TEST_ASSERT_FALSE(file_url("", "", "v0.6.0", "a.bin", &u));
}

static void test_offer() {
	Manifest m;
	std::string why;
	TEST_ASSERT_TRUE(parse(manifest(file("c.bin", "cyd", 10, SHA_A) + "," + file("a.bin", "avr", 10, SHA_A)), &m, &why));
	Offer o = offer(m, "0.5.0", "0.1");
	TEST_ASSERT_TRUE(o.cyd);
	TEST_ASSERT_TRUE(o.avr);
	o = offer(m, "0.6.0", "0.2");
	TEST_ASSERT_FALSE(o.cyd);
	TEST_ASSERT_FALSE(o.avr);
	o = offer(m, "0.5.0", "");
	TEST_ASSERT_FALSE(o.avr);
	m.cyd.ok = false;
	TEST_ASSERT_FALSE(offer(m, "0.5.0", "0.1").cyd);
}

static void test_download() {
	File f;
	f.ok = true;
	f.name = "a.bin";
	f.size = 3;
	f.sha256 = SHA_A;
	Download d;
	std::string why;
	d.begin(f);
	TEST_ASSERT_TRUE(d.length_ok(3, &why));
	TEST_ASSERT_TRUE(d.length_ok(-1, &why));
	TEST_ASSERT_FALSE(d.length_ok(4, &why));
	TEST_ASSERT_TRUE(d.feed((const uint8_t *)"ab", 2));
	TEST_ASSERT_TRUE(d.feed((const uint8_t *)"c", 1));
	TEST_ASSERT_TRUE_MESSAGE(d.end(&why), why.c_str());
	d.begin(f);
	TEST_ASSERT_FALSE(d.feed((const uint8_t *)"abcd", 4));
	TEST_ASSERT_FALSE(d.end(&why));
	d.begin(f);
	d.feed((const uint8_t *)"ab", 2);
	TEST_ASSERT_FALSE(d.end(&why));
	TEST_ASSERT_TRUE(why.find("short") != std::string::npos);
	d.begin(f);
	d.feed((const uint8_t *)"abd", 3);
	TEST_ASSERT_FALSE(d.end(&why));
	TEST_ASSERT_TRUE(why.find("SHA-256") != std::string::npos);
}

static void test_room() {
	std::string why;
	// plain http needs only the buffer; https also needs TLS's records in one block
	TEST_ASSERT_TRUE(room(false, 6000, 4096, &why));
	TEST_ASSERT_FALSE(room(false, 3000, 4096, &why));
	TEST_ASSERT_TRUE(room(true, TLS_NEED + 4096, 4096, &why));
	TEST_ASSERT_FALSE(room(true, TLS_NEED - 1, 4096, &why));
	TEST_ASSERT_TRUE(why.find("memory") != std::string::npos);
	TEST_ASSERT_TRUE(url_tls("https://x/y"));
	TEST_ASSERT_FALSE(url_tls("http://x/y"));
}

// the manifest of the real v0.5.0 release, as the release workflow wrote it
static void test_real_release_manifest() {
	const std::string json = "{\n \"format\": 1,\n \"version\": \"0.5.0\",\n \"tag\": \"v0.5.0\",\n \"date\": \"2026-12-18\",\n \"notes\": \"https://github.com/halucinatedhex/OpenDDS/releases/tag/v0.5.0\",\n \"avr_version\": \"0.2\",\n \"files\": [\n  {\n   \"name\": \"cyd-update.bin\",\n   \"size\": 1779264,\n   \"sha256\": \"20715f62da395a16f1b992c809eb974474dd1a910ffa2be29608fcb2b0b96220\",\n   \"part\": \"cyd\"\n  },\n  {\n   \"name\": \"avr-firmware.bin\",\n   \"size\": 4330,\n   \"sha256\": \"45a8ff0dc93d88b0103ad975472e1fcf70b06b55c6939b7aa4ce64adeee0a579\",\n   \"part\": \"avr\"\n  },\n  {\n   \"name\": \"cyd-full.bin\",\n   \"size\": 1844800,\n   \"sha256\": \"85ac2ae27e7fe8232f9537ed333c1eec0062e0132da7d2429b77fd787200885a\",\n   \"part\": \"cyd-full\"\n  }\n ]\n}\n";
	upd::Manifest m;
	std::string why;
	TEST_ASSERT_TRUE_MESSAGE(upd::parse(json, &m, &why), why.c_str());
	TEST_ASSERT_EQUAL_STRING("0.5.0", m.version.c_str());
	TEST_ASSERT_EQUAL_STRING("v0.5.0", m.tag.c_str());
	TEST_ASSERT_TRUE(m.cyd.ok && m.avr.ok);
	TEST_ASSERT_EQUAL(1779264, m.cyd.size);
	TEST_ASSERT_EQUAL(4330, m.avr.size);
	upd::Offer o = upd::offer(m, "0.5.0-dev", "0.2");
	TEST_ASSERT_TRUE(o.cyd);    // a dev build is offered its release
	TEST_ASSERT_FALSE(o.avr);   // the AVR already runs 0.2
	TEST_ASSERT_FALSE(upd::offer(m, "0.5.0", "0.2").cyd);
	std::string url;
	TEST_ASSERT_TRUE(upd::file_url("", "halucinatedhex/OpenDDS", m.tag, m.cyd.name, &url));
	TEST_ASSERT_EQUAL_STRING("https://github.com/halucinatedhex/OpenDDS/releases/download/v0.5.0/cyd-update.bin", url.c_str());
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_real_release_manifest);
	RUN_TEST(test_sha256);
	RUN_TEST(test_parse_good);
	RUN_TEST(test_parse_refusals);
	RUN_TEST(test_bad_files_left_out);
	RUN_TEST(test_versions);
	RUN_TEST(test_urls);
	RUN_TEST(test_offer);
	RUN_TEST(test_download);
	RUN_TEST(test_room);
	return UNITY_END();
}
