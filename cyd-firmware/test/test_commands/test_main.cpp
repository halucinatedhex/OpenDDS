#include <map>
#include <unity.h>
#include <string>
#include <vector>
#include "commands.h"

using namespace proto;

struct Frame { uint8_t cmd; std::vector<uint8_t> p; };
static std::vector<Frame> frames;
static LinkErr next_err;

static LinkErr fake(uint8_t cmd, const uint8_t *p, size_t n, Reply *r) {
	frames.push_back({cmd, std::vector<uint8_t>(p, p + n)});
	r->status = ST_OK;
	r->len = 0;
	if (cmd == CMD_PING) { r->len = 3; r->payload[0] = 1; r->payload[1] = 0; r->payload[2] = 1; }
	if (cmd == CMD_STATUS) {
		const uint8_t s[9] = {1, 0, 0x78, 0x56, 0x34, 0x12, 3, 0, 0};
		r->len = 9;
		for (int i = 0; i < 9; i++) r->payload[i] = s[i];
	}
	return next_err;
}

struct MemStore : Store {
	std::map<int, State> m;
	bool load(int slot, State &s, uint8_t *) override { if (!m.count(slot)) return false; s = m[slot]; return true; }
	bool save(int slot, const State &s, const uint8_t *) override { m[slot] = s; return true; }
};

static Pots *pots;
static MemStore *store;
static Instrument *inst;
static scpi::Parser *p;
static std::string wifi_ssid, wifi_pass, page_pass;
static bool abort_ack;
static std::string theme = "BENCH";
static int bright = 80;

void setUp() {
	frames.clear();
	next_err = LINK_OK;
	pots = new Pots(fake);
	store = new MemStore();
	inst = new Instrument(fake, *pots, store);
	inst->begin();
	p = new scpi::Parser();
	NetInfo net;
	net.ip = [] { return std::string("192.168.1.50"); };
	net.host = [] { return std::string("cyd-dds"); };
	net.status = [] { return std::string("CONNECTED"); };
	net.set_wifi = [](const std::string &s, const std::string &pw) { wifi_ssid = s; wifi_pass = pw; return 0; };
	net.set_page_pass = [](const std::string &pw) { page_pass = pw; return 0; };
	net.has_page_pass = [] { return !page_pass.empty(); };
	page_pass.clear();
	SysInfo sys;
	sys.serial = "A1B2C3D4E5F6";
	sys.link_errors = [] { return 5u; };
	sys.link_abort = [] { return abort_ack; };
	sys.theme_get = [] { return theme; };
	sys.theme_set = [](const std::string &t) {
		if (t != "BENCH" && t != "SYNTH" && t != "PAPER") return -224;
		theme = t;
		return 0;
	};
	sys.bright_get = [] { return bright; };
	sys.bright_set = [](int b) { if (b < 10 || b > 100) return -222; bright = b; return 0; };
	abort_ack = true;
	register_commands(*p, *inst, fake, *pots, net, sys);
	frames.clear();
}
void tearDown() { delete p; delete inst; delete store; delete pots; }

static std::string run(const char *l) { return p->execute(l); }
static std::string err() { return p->pop_error(); }

static void test_identity_and_commons() {
	TEST_ASSERT_EQUAL_STRING("CYD-DDS,DDS-1,A1B2C3D4E5F6," CYD_VERSION "/0.1", run("*IDN?").c_str());
	TEST_ASSERT_EQUAL_STRING("1", run("*OPC?").c_str());
	TEST_ASSERT_EQUAL_STRING("1999.0", run("SYST:VERS?").c_str());
	run("BOGUS");
	run("*CLS");
	TEST_ASSERT_EQUAL_STRING("0,\"No error\"", run("SYST:ERR?").c_str());
	TEST_ASSERT_EQUAL_STRING("NOMINAL", run("CAL:STAT?").c_str());
	run("*IDN");                                     // query-only header used as a command
	TEST_ASSERT_EQUAL_STRING("-113,\"Undefined header\"", err().c_str());
	run("*RST?");
	TEST_ASSERT_EQUAL_STRING("-113,\"Undefined header\"", err().c_str());
}

static void test_frequency_and_function() {
	TEST_ASSERT_EQUAL_STRING("1000", run("FREQ 1kHz;FREQ?").c_str());
	TEST_ASSERT_EQUAL_STRING("12345.678", run("SOUR:FREQ 12345.678;:SOUR:FREQ?").c_str());
	TEST_ASSERT_EQUAL_STRING("250000", run("FREQ MAX;FREQ?").c_str());
	TEST_ASSERT_EQUAL_STRING("0.01", run("FREQ MIN;FREQ?").c_str());
	run("FREQ 300kHz");
	TEST_ASSERT_EQUAL_STRING("-222,\"Data out of range\"", err().c_str());
	run("FREQ");
	TEST_ASSERT_EQUAL_STRING("-109,\"Missing parameter\"", err().c_str());
	run("FREQ \"abc\"");
	TEST_ASSERT_EQUAL_STRING("-104,\"Data type error\"", err().c_str());
	run("FREQ 1,2");
	TEST_ASSERT_EQUAL_STRING("-108,\"Parameter not allowed\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("TRI", run("FUNC TRI;FUNC?").c_str());
	TEST_ASSERT_EQUAL_STRING("NRAM", run("FUNC NRAMP;FUNC?").c_str());
	TEST_ASSERT_EQUAL_STRING("SIN", run("SOUR:FUNC:SHAP SINUSOID;FUNC?").c_str());
	run("FUNC FOO");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
}

static void test_levels() {
	TEST_ASSERT_EQUAL_STRING("2;1", run("VOLT 2;VOLT:OFFS 1;VOLT?;VOLT:OFFS?").c_str());
	run("VOLT 9;VOLT:OFFS 0");                     // 1 + 4.5 > 5: VOLT 9 fails, the rest is skipped
	TEST_ASSERT_EQUAL_STRING("-222,\"Data out of range\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("2;1", run("VOLT?;VOLT:OFFS?").c_str());
	TEST_ASSERT_EQUAL_STRING("9;0", run("VOLT:OFFS 0;VOLT 9;VOLT?;VOLT:OFFS?").c_str());
	TEST_ASSERT_EQUAL_STRING("0.5", run("VOLT 500mV;VOLT?").c_str());
	TEST_ASSERT_EQUAL_STRING("10", run("VOLT MAX;VOLT?").c_str());
}

static void test_output_sync_hs_sweep() {
	TEST_ASSERT_EQUAL_STRING("1", run("OUTP ON;OUTP?").c_str());
	TEST_ASSERT_EQUAL(CMD_RUN, frames.back().cmd);
	TEST_ASSERT_EQUAL_STRING("0", run("OUTP:STAT 0;OUTP?").c_str());
	TEST_ASSERT_EQUAL_STRING("1;0", run("OUTP:SYNC ON;OUTP:SYNC?;HS:STAT?").c_str());
	TEST_ASSERT_EQUAL_STRING("1;0;500", run("HS:FREQ 500;HS:STAT ON;HS:STAT?;OUTP:SYNC?;HS:FREQ?").c_str());
	run("OUTP MAYBE");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("100;20000;2;LOG;1",
		run("SWE:STAR 100;SWE:STOP 20kHz;SWE:TIME 2;SWE:SPAC LOG;SWE:STAT ON;"
		    "SWE:STAR?;SWE:STOP?;SWE:TIME?;SWE:SPAC?;SWE:STAT?").c_str());
	TEST_ASSERT_EQUAL_STRING("0", run("SOUR:SWE:STAT OFF;SWE:STAT?").c_str());
}

static void test_user_data() {
	std::string csv = "DATA:USER ";
	for (int i = 0; i < 256; i++) { csv += std::to_string(i); if (i < 255) csv += ","; }
	run(csv.c_str());
	TEST_ASSERT_EQUAL(0, p->error_count());
	TEST_ASSERT_EQUAL(200, inst->user_table()[200]);
	std::string blk = "DATA:USER #3256" + std::string(256, '\x07');
	p->execute(blk);
	TEST_ASSERT_EQUAL(0, p->error_count());
	TEST_ASSERT_EQUAL(7, inst->user_table()[0]);
	run("DATA:USER 1,2,3");
	TEST_ASSERT_EQUAL_STRING("-109,\"Missing parameter\"", err().c_str());
	std::string bad = "DATA:USER 256";
	for (int i = 1; i < 256; i++) bad += ",0";
	run(bad.c_str());
	TEST_ASSERT_EQUAL_STRING("-222,\"Data out of range\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("USER", run("FUNC USER;FUNC?").c_str());
}

static void test_presets() {
	run("FREQ 4321;*SAV 2;FREQ 10;*RCL 2");
	TEST_ASSERT_EQUAL_STRING("4321", run("FREQ?").c_str());
	run("*RCL 7");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
	run("*SAV 10");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
	run("*RST");
	TEST_ASSERT_EQUAL_STRING("1000;0", run("FREQ?;OUTP?").c_str());
}

static void test_lan() {
	run("SYST:COMM:LAN:SSID \"home net\",\"secret\"");
	TEST_ASSERT_EQUAL(0, p->error_count());
	TEST_ASSERT_EQUAL_STRING("home net", wifi_ssid.c_str());
	TEST_ASSERT_EQUAL_STRING("secret", wifi_pass.c_str());
	TEST_ASSERT_EQUAL_STRING("192.168.1.50;cyd-dds;CONNECTED", run("SYST:COMM:LAN:IP?;SYST:COMM:LAN:HOST?;SYST:COMM:LAN:STAT?").c_str());
	run("SYST:COMM:LAN:SSID \"only\"");
	TEST_ASSERT_EQUAL_STRING("-109,\"Missing parameter\"", err().c_str());
}

static void test_diag() {
	TEST_ASSERT_EQUAL_STRING("1,0,1", run("DIAG:PING?").c_str());
	TEST_ASSERT_EQUAL_STRING("00,010001", run("DIAG:LINK? \"01\"").c_str());
	TEST_ASSERT_EQUAL_STRING("00,-", run("DIAG:LINK? \"0278563412\"").c_str());
	TEST_ASSERT_EQUAL(CMD_SET_INC, frames.back().cmd);
	TEST_ASSERT_EQUAL(0x12, frames.back().p[3]);
	run("DIAG:LINK? \"0B000105\"");                 // raw POT_STEP would bypass position tracking
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
	run("DIAG:LINK? \"0G\"");
	TEST_ASSERT_EQUAL_STRING("-104,\"Data type error\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("1,0,305419896,3,0", run("DIAG:STAT?").c_str());
	TEST_ASSERT_EQUAL_STRING("5", run("DIAG:INFO?").c_str());
	run("DIAG:POT A,40");
	TEST_ASSERT_EQUAL(40, pots->pos(Pots::AMPLITUDE));
	run("DIAG:POT X,4");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
	run("DIAG:POTHOME");
	TEST_ASSERT_EQUAL(0, pots->pos(Pots::OFFSET));
	run("DIAG:LINKABORT");
	TEST_ASSERT_EQUAL(0, p->error_count());
	abort_ack = false;
	run("DIAG:LINKABORT");
	TEST_ASSERT_EQUAL_STRING("-240,\"Hardware error\"", err().c_str());
	next_err = LINK_NO_ACK;
	run("DIAG:PING?");
	TEST_ASSERT_EQUAL_STRING("-240,\"Hardware error\"", err().c_str());
	run("FREQ 500");
	TEST_ASSERT_EQUAL_STRING("-240,\"Hardware error\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("CYD-DDS,DDS-1,A1B2C3D4E5F6," CYD_VERSION "/?", run("*IDN?").c_str());
}

static void test_display() {
	TEST_ASSERT_EQUAL_STRING("SYNTH", run("DISP:THEM SYNTH;DISP:THEM?").c_str());
	TEST_ASSERT_EQUAL_STRING("PAPER", run("DISPLAY:THEME paper;DISP:THEM?").c_str());
	run("DISP:THEM FOO");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("50", run("DISP:BRIG 50;DISP:BRIG?").c_str());
	run("DISP:BRIG 5");
	TEST_ASSERT_EQUAL_STRING("-222,\"Data out of range\"", err().c_str());
	run("DISP:BRIG 50.5");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
}

static void test_web_support() {
	std::string csv = "DATA:USER ";
	for (int i = 0; i < 256; i++) { csv += std::to_string(255 - i); if (i < 255) csv += ","; }
	run(csv.c_str());
	std::string back = run("DATA:USER?");
	TEST_ASSERT_EQUAL_STRING(csv.substr(10).c_str(), back.c_str());
	TEST_ASSERT_EQUAL_STRING("0", run("MEM:STAT:VAL? 3").c_str());
	run("FREQ 1234;VOLT 2;*SAV 3");
	TEST_ASSERT_EQUAL_STRING("1", run("MEMORY:STATE:VALID? 3").c_str());
	TEST_ASSERT_EQUAL_STRING("1234,SIN,2,0", run("MEM:STAT:SUMM? 3").c_str());
	TEST_ASSERT_EQUAL_STRING("\"\"", run("MEM:STAT:SUMM? 4").c_str());
	run("MEM:STAT:VAL? 12");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", err().c_str());
	TEST_ASSERT_EQUAL_STRING("0", run("SYST:COMM:LAN:WPAS?").c_str());
	run("SYST:COMM:LAN:WPAS \"s3cret\"");
	TEST_ASSERT_EQUAL_STRING("s3cret", page_pass.c_str());
	TEST_ASSERT_EQUAL_STRING("1", run("SYST:COMM:LAN:WPAS?").c_str());
	run("SYST:COMM:LAN:WPAS \"\"");
	TEST_ASSERT_EQUAL_STRING("0", run("SYST:COMM:LAN:WPAS?").c_str());
	run("DIAG:WEB?");
	TEST_ASSERT_EQUAL_STRING("-113,\"Undefined header\"", err().c_str());
}

static void test_update_commands() {
	scpi::Parser q;
	q.add("BOGUS:X", [](scpi::Ctx &) {});
	UpdInfo none;
	register_update_commands(q, none);
	q.execute("SYST:UPD:CHEC");
	TEST_ASSERT_EQUAL_STRING("-113,\"Undefined header\"", q.pop_error().c_str());

	static int checks = 0, installs_cyd = 0, aborts = 0, reboots = 0, fails = 0;
	static std::string url = "", last_sha, last_part;
	static uint32_t last_size = 0;
	static std::string data;
	UpdInfo u;
	u.check = [] { checks++; };
	u.state = [] { return std::string("\"IDLE\",\"\""); };
	u.latest = [] { return std::string("\"0.6.0\",\"0.2\",1,0"); };
	u.install = [](const std::string &part) { if (part == "CYD") { installs_cyd++; return 0; } return -221; };
	u.url_get = [] { return url; };
	u.url_set = [](const std::string &v) { url = v; return 0; };
	u.local_begin = [](uint32_t size, const std::string &sha, const std::string &part) {
		last_size = size;
		last_sha = sha;
		last_part = part;
		return 0;
	};
	u.local_data = [](const uint8_t *b, size_t n) { data.append((const char *)b, n); return 0; };
	u.local_end = [] { return 0; };
	u.local_abort = [] { aborts++; };
	u.reboot = [] { reboots++; };
	u.ota_diag = [] { return std::string("ota_0,VALID,-1"); };
	u.fail_next = [] { fails++; };
	scpi::Parser r;
	register_update_commands(r, u);
	r.execute("SYST:UPD:CHEC");
	TEST_ASSERT_EQUAL(1, checks);
	TEST_ASSERT_EQUAL_STRING("\"IDLE\",\"\"", r.execute("SYSTEM:UPDATE:STATE?").c_str());
	TEST_ASSERT_EQUAL_STRING("\"0.6.0\",\"0.2\",1,0", r.execute("SYST:UPD:LAT?").c_str());
	r.execute("SYST:UPD:INST CYD");
	TEST_ASSERT_EQUAL(1, installs_cyd);
	r.execute("SYST:UPD:INST AVR");
	TEST_ASSERT_EQUAL_STRING("-221,\"Settings conflict\"", r.pop_error().c_str());
	r.execute("SYST:UPD:INST BOTH");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", r.pop_error().c_str());
	r.execute("SYST:UPD:URL \"http://192.168.1.2:8000/m.json\"");
	TEST_ASSERT_EQUAL_STRING("\"http://192.168.1.2:8000/m.json\"", r.execute("SYST:UPD:URL?").c_str());
	r.execute("SYST:UPD:URL \"ftp://x/y\"");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", r.pop_error().c_str());
	r.execute("SYST:UPD:URL \"\"");
	TEST_ASSERT_EQUAL_STRING("\"\"", r.execute("SYST:UPD:URL?").c_str());
	r.execute("SYST:UPD:LOC:BEG 1234,\"" + std::string(64, 'a') + "\"");
	TEST_ASSERT_EQUAL(1234, last_size);
	TEST_ASSERT_EQUAL(64, last_sha.size());
	TEST_ASSERT_EQUAL_STRING("CYD", last_part.c_str());   // the default target
	r.execute("SYST:UPD:LOC:BEG 1234,\"abc\"");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", r.pop_error().c_str());
	r.execute("SYST:UPD:LOC:BEG 4000,\"" + std::string(64, 'b') + "\",AVR");
	TEST_ASSERT_EQUAL_STRING("AVR", last_part.c_str());
	TEST_ASSERT_EQUAL(4000, last_size);
	r.execute("SYST:UPD:LOC:BEG 14273,\"" + std::string(64, 'b') + "\",AVR");   // over the AVR's app area
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", r.pop_error().c_str());
	r.execute("SYST:UPD:LOC:BEG 100,\"" + std::string(64, 'b') + "\",BOTH");
	TEST_ASSERT_EQUAL_STRING("-224,\"Illegal parameter value\"", r.pop_error().c_str());
	r.execute("SYST:UPD:LOC:BEG 100,\"" + std::string(64, 'b') + "\",AVR,1");
	TEST_ASSERT_EQUAL_STRING("-108,\"Parameter not allowed\"", r.pop_error().c_str());
	r.execute(std::string("SYST:UPD:LOC:DATA #13a\x00" "c", 24));
	TEST_ASSERT_EQUAL(3, data.size());
	TEST_ASSERT_EQUAL(0, data[1]);
	r.execute("SYST:UPD:LOC:DATA 12");
	TEST_ASSERT_EQUAL_STRING("-104,\"Data type error\"", r.pop_error().c_str());
	r.execute("SYST:UPD:LOC:END");
	r.execute("SYST:UPD:LOC:ABOR");
	TEST_ASSERT_EQUAL(1, aborts);
	r.execute("SYST:REB");
	TEST_ASSERT_EQUAL(1, reboots);
	TEST_ASSERT_EQUAL_STRING("ota_0,VALID,-1", r.execute("DIAG:OTA?").c_str());
	r.execute("DIAG:OTA:FAILNEXT");
	TEST_ASSERT_EQUAL(1, fails);
	TEST_ASSERT_EQUAL(0, r.error_count());

	// over the network (TCP 5025, the web page), nothing that can bring in an arbitrary image
	const std::string protect = "-203,\"Command protected\"";
	r.execute("SYST:UPD:URL \"http://evil/m.json\"", true);
	TEST_ASSERT_EQUAL_STRING(protect.c_str(), r.pop_error().c_str());
	TEST_ASSERT_EQUAL_STRING("\"\"", r.execute("SYST:UPD:URL?", true).c_str());   // reading it is fine
	last_size = 0;
	r.execute("SYST:UPD:LOC:BEG 99,\"" + std::string(64, 'a') + "\"", true);
	TEST_ASSERT_EQUAL_STRING(protect.c_str(), r.pop_error().c_str());
	TEST_ASSERT_EQUAL(0, last_size);
	size_t had = data.size();
	r.execute("SYST:UPD:LOC:DATA #13abc", true);
	TEST_ASSERT_EQUAL_STRING(protect.c_str(), r.pop_error().c_str());
	TEST_ASSERT_EQUAL(had, data.size());
	r.execute("SYST:UPD:LOC:END", true);
	TEST_ASSERT_EQUAL_STRING(protect.c_str(), r.pop_error().c_str());
	r.execute("DIAG:OTA:FAILNEXT", true);
	TEST_ASSERT_EQUAL_STRING(protect.c_str(), r.pop_error().c_str());
	TEST_ASSERT_EQUAL(1, fails);
	r.execute("SYST:UPD:CHEC;SYST:UPD:INST CYD", true);   // checking and installing a release stay open
	TEST_ASSERT_EQUAL(2, checks);
	TEST_ASSERT_EQUAL(2, installs_cyd);
	TEST_ASSERT_EQUAL(0, r.error_count());
}

int main() {
	UNITY_BEGIN();
	RUN_TEST(test_identity_and_commons);
	RUN_TEST(test_frequency_and_function);
	RUN_TEST(test_levels);
	RUN_TEST(test_output_sync_hs_sweep);
	RUN_TEST(test_user_data);
	RUN_TEST(test_presets);
	RUN_TEST(test_lan);
	RUN_TEST(test_diag);
	RUN_TEST(test_display);
	RUN_TEST(test_web_support);
	RUN_TEST(test_update_commands);
	return UNITY_END();
}
