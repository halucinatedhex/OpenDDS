/* Host tests for proto.c: make -C avr-firmware test */
#include <stdio.h>
#include <string.h>
#include "proto.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

/* ---- fake dds_ops that records calls ---- */
static int calls;
static uint32_t got_inc;
static uint8_t got_a, got_b, got_c;
static uint8_t got_table[256];
static char got_text[17];
static uint8_t dac_accept = 1;

static void f_set_inc(uint32_t inc) { calls++; got_inc = inc; }
static void f_sel_wave(uint8_t id) { calls++; got_a = id; }
static void f_load_table(uint8_t off, const uint8_t *d, uint8_t n) { calls++; got_a = off; got_b = n; memcpy(&got_table[off], d, n); }
static void f_run(uint8_t mode) { calls++; got_a = mode; }
static void f_stop(uint8_t idle) { calls++; got_a = idle; }
static uint8_t f_set_dac(uint8_t v) { calls++; got_a = v; return dac_accept; }
static void f_set_hs(uint8_t cs, uint16_t ocr) { calls++; got_a = cs; got_inc = ocr; }
static void f_lcd(uint8_t row, const char *t) { calls++; got_a = row; memcpy(got_text, t, 16); got_text[16] = 0; }
static void f_status(uint8_t out[STATUS_LEN]) { calls++; for (int i = 0; i < STATUS_LEN; i++) out[i] = (uint8_t)(0x10 + i); }
static void f_pot_step(uint8_t pot, uint8_t dir, uint8_t count) { calls++; got_a = pot; got_b = dir; got_c = count; }
static int boot_requests;
static void f_enter_boot(void) { calls++; boot_requests++; }

static const struct dds_ops OPS = {
	f_set_inc, f_sel_wave, f_load_table, f_run, f_stop, f_set_dac, f_set_hs, f_lcd, f_status, f_pot_step,
	f_enter_boot
};

static uint8_t rep[PROTO_REPLY_BUF];

/* Build a request frame with a correct CRC and run it. Returns reply length. */
static uint8_t send(uint8_t cmd, const uint8_t *payload, uint8_t len) {
	uint8_t req[PROTO_MAX_FRAME + 8];
	req[0] = PROTO_SYNC; req[1] = cmd; req[2] = len;
	if (len) memcpy(&req[3], payload, len);
	req[3 + len] = crc8(&req[1], (uint8_t)(len + 2));
	calls = 0;
	memset(rep, 0xEE, sizeof rep);
	return proto_handle(req, (uint8_t)(len + 4), rep, &OPS);
}

static int reply_crc_ok(uint8_t n) {
	return n >= 4 && rep[0] == PROTO_SYNC && rep[2] == n - 4 && rep[n - 1] == crc8(&rep[1], (uint8_t)(n - 2));
}

static void test_crc8_check_value(void) {
	CHECK(crc8((const uint8_t *)"123456789", 9) == 0xF4);
}

static void test_ping(void) {
	uint8_t n = send(CMD_PING, NULL, 0);
	CHECK(n == 7);
	CHECK(rep[0] == 0xA5 && rep[1] == ST_OK && rep[2] == 3);
	CHECK(rep[3] == PROTO_VERSION && rep[4] == FW_MAJOR && rep[5] == FW_MINOR);
	CHECK(reply_crc_ok(n));
}

static void test_set_inc_little_endian(void) {
	const uint8_t p[] = {0x78, 0x56, 0x34, 0x12};
	uint8_t n = send(CMD_SET_INC, p, 4);
	CHECK(rep[1] == ST_OK && calls == 1 && got_inc == 0x12345678);
	CHECK(reply_crc_ok(n));
}

static void test_bad_crc_calls_nothing(void) {
	uint8_t req[] = {0xA5, CMD_PING, 0, 0};
	req[3] = (uint8_t)(crc8(&req[1], 2) ^ 0x01);
	calls = 0;
	uint8_t n = proto_handle(req, 4, rep, &OPS);
	CHECK(rep[1] == ST_BAD_CRC && calls == 0);
	CHECK(reply_crc_ok(n));
}

static void test_bad_frame_shape_is_bad_len(void) {
	uint8_t req[] = {0x5A, CMD_PING, 0, 0};          /* wrong sync */
	req[3] = crc8(&req[1], 2);
	uint8_t n = proto_handle(req, 4, rep, &OPS);
	CHECK(rep[1] == ST_BAD_LEN && reply_crc_ok(n));
	uint8_t req2[] = {0xA5, CMD_PING, 5, 0};         /* len disagrees with frame size */
	n = proto_handle(req2, 4, rep, &OPS);
	CHECK(rep[1] == ST_BAD_LEN && reply_crc_ok(n));
	n = proto_handle(req2, 2, rep, &OPS);            /* too short */
	CHECK(rep[1] == ST_BAD_LEN && reply_crc_ok(n));
}

static void test_unknown_cmd(void) {
	send(0x7F, NULL, 0);
	CHECK(rep[1] == ST_BAD_CMD && calls == 0);
}

static void test_wrong_length(void) {
	const uint8_t p[] = {1, 2, 3};
	send(CMD_SET_INC, p, 3);
	CHECK(rep[1] == ST_BAD_LEN && calls == 0);
}

static void test_sel_wave_range(void) {
	uint8_t id = 7;
	send(CMD_SEL_WAVE, &id, 1);
	CHECK(rep[1] == ST_BAD_ARG && calls == 0);
	id = 6;
	send(CMD_SEL_WAVE, &id, 1);
	CHECK(rep[1] == ST_OK && calls == 1 && got_a == 6);
}

static void test_load_table(void) {
	uint8_t p[65];
	for (int i = 0; i < 65; i++) p[i] = (uint8_t)i;
	p[0] = 200;                                       /* 200 + 64 > 256 */
	send(CMD_LOAD_TABLE, p, 65);
	CHECK(rep[1] == ST_BAD_ARG && calls == 0);
	p[0] = 192;                                       /* 192 + 64 == 256: allowed */
	send(CMD_LOAD_TABLE, p, 65);
	CHECK(rep[1] == ST_OK && calls == 1 && got_a == 192 && got_b == 64 && got_table[255] == 64);
	send(CMD_LOAD_TABLE, p, 1);                       /* offset only, no data */
	CHECK(rep[1] == ST_BAD_LEN && calls == 0);
}

static void test_run_mode_range(void) {
	uint8_t m = 2;
	send(CMD_RUN, &m, 1);
	CHECK(rep[1] == ST_BAD_ARG && calls == 0);
	m = 1;
	send(CMD_RUN, &m, 1);
	CHECK(rep[1] == ST_OK && got_a == 1);
}

static void test_set_hs(void) {
	uint8_t p[] = {6, 0x3F, 0x1F};
	send(CMD_SET_HS, p, 3);
	CHECK(rep[1] == ST_BAD_ARG && calls == 0);
	p[0] = 1;
	send(CMD_SET_HS, p, 3);
	CHECK(rep[1] == ST_OK && got_a == 1 && got_inc == 0x1F3F);
}

static void test_set_dac_refused_while_running(void) {
	uint8_t v = 200;
	dac_accept = 0;
	send(CMD_SET_DAC, &v, 1);
	CHECK(rep[1] == ST_BAD_ARG && calls == 1);
	dac_accept = 1;
	send(CMD_SET_DAC, &v, 1);
	CHECK(rep[1] == ST_OK && got_a == 200);
}

static void test_lcd(void) {
	uint8_t p[17] = {2, 'h','e','l','l','o',' ',' ',' ',' ',' ',' ',' ',' ',' ',' ','!'};
	send(CMD_LCD, p, 17);
	CHECK(rep[1] == ST_BAD_ARG && calls == 0);
	p[0] = 1;
	send(CMD_LCD, p, 17);
	CHECK(rep[1] == ST_OK && got_a == 1 && strcmp(got_text, "hello          !") == 0);
	send(CMD_LCD, p, 16);
	CHECK(rep[1] == ST_BAD_LEN);
}

static void test_pot_step_ranges(void) {
	uint8_t p[3] = {0, 1, 0};
	send(CMD_POT_STEP, p, 3);  CHECK(rep[1] == ST_BAD_ARG && calls == 0);   /* count 0 */
	p[2] = 128;
	send(CMD_POT_STEP, p, 3);  CHECK(rep[1] == ST_BAD_ARG && calls == 0);   /* count 128 */
	p[2] = 5; p[0] = 2;
	send(CMD_POT_STEP, p, 3);  CHECK(rep[1] == ST_BAD_ARG && calls == 0);   /* pot 2 */
	p[0] = 1; p[1] = 2;
	send(CMD_POT_STEP, p, 3);  CHECK(rep[1] == ST_BAD_ARG && calls == 0);   /* dir 2 */
	p[1] = 0; p[2] = 127;
	send(CMD_POT_STEP, p, 3);
	CHECK(rep[1] == ST_OK && got_a == 1 && got_b == 0 && got_c == 127);
}

static void test_status_payload(void) {
	uint8_t n = send(CMD_STATUS, NULL, 0);
	CHECK(n == 4 + STATUS_LEN && rep[1] == ST_OK && rep[2] == STATUS_LEN);
	CHECK(rep[3] == 0x10 && rep[3 + STATUS_LEN - 1] == 0x10 + STATUS_LEN - 1);
	CHECK(reply_crc_ok(n));
}

static void test_enter_boot(void) {
	boot_requests = 0;
	uint8_t n = send(CMD_ENTER_BOOT, NULL, 0);
	CHECK(rep[1] == ST_OK && boot_requests == 1 && reply_crc_ok(n));   /* the jump happens after the reply */
	uint8_t x = 0;
	send(CMD_ENTER_BOOT, &x, 1);
	CHECK(rep[1] == ST_BAD_LEN && boot_requests == 1);
}

int main(void) {
	test_crc8_check_value();
	test_ping();
	test_set_inc_little_endian();
	test_bad_crc_calls_nothing();
	test_bad_frame_shape_is_bad_len();
	test_unknown_cmd();
	test_wrong_length();
	test_sel_wave_range();
	test_load_table();
	test_run_mode_range();
	test_set_hs();
	test_set_dac_refused_while_running();
	test_lcd();
	test_pot_step_ranges();
	test_status_payload();
	test_enter_boot();
	if (failures) { printf("%d proto test(s) FAILED\n", failures); return 1; }
	printf("all proto tests passed\n");
	return 0;
}
