/* Host tests for the bootloader's frame handling: make -C avr-firmware test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "proto.h"
#include "boot/bootproto.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

/* ---- fake flash: 16 KB, erased 0xFF; counts page programs ---- */
static uint8_t flash[16384];
static int programs;
static void f_write(uint16_t addr, const uint8_t *d) { programs++; memcpy(&flash[addr], d, BOOT_PAGE); }
static uint8_t f_read(uint16_t addr) { return flash[addr]; }
static const struct boot_flash F = {f_write, f_read};

static struct boot_state S;
static uint8_t rep[PROTO_REPLY_BUF];

static uint8_t req_(uint8_t cmd, const uint8_t *p, uint8_t len) {
	uint8_t q[PROTO_MAX_FRAME];
	q[0] = PROTO_SYNC; q[1] = cmd; q[2] = len;
	if (len) memcpy(&q[3], p, len);
	q[3 + len] = crc8(&q[1], (uint8_t)(len + 2));
	return boot_handle(q, (uint8_t)(len + 4), rep, &S, &F);
}
static uint8_t status(void) { return rep[1]; }

static uint8_t write_chunk(uint8_t chunk, const uint8_t *d64) {
	uint8_t p[65];
	p[0] = chunk;
	memcpy(&p[1], d64, 64);
	req_(CMD_BOOT_WRITE, p, 65);
	return status();
}

static void reset_flash(void) { memset(flash, 0xFF, sizeof flash); programs = 0; boot_init(&S); }

/* image of n bytes, padded with 0xFF to whole pages, then the trailer page (chunks 222, 223) */
static uint8_t image[BOOT_APP_SIZE];
static void make_image(uint16_t n) {
	memset(image, 0xFF, sizeof image);
	for (uint16_t i = 0; i < n; i++) image[i] = (uint8_t)(rand() & 0xFF);
	uint16_t crc = 0xFFFF;
	for (uint16_t i = 0; i < n; i++) crc = crc16_update(crc, image[i]);
	image[BOOT_TRAILER] = (uint8_t)n; image[BOOT_TRAILER + 1] = (uint8_t)(n >> 8);
	image[BOOT_TRAILER + 2] = (uint8_t)crc; image[BOOT_TRAILER + 3] = (uint8_t)(crc >> 8);
}
static int send_image(uint16_t n, int stop_at) {
	uint8_t chunks = (uint8_t)(((n + BOOT_PAGE - 1) / BOOT_PAGE) * 2);
	for (uint8_t c = 0; c < chunks; c++) {
		if (c == stop_at) return 0;
		if (write_chunk(c, &image[c * 64]) != ST_OK) return 0;
	}
	if (write_chunk(222, &image[222 * 64]) != ST_OK) return 0;
	return write_chunk(223, &image[223 * 64]) == ST_OK;
}

static void test_crc(void) {
	uint16_t c = 0xFFFF;
	const char *s = "123456789";
	while (*s) c = crc16_update(c, (uint8_t)*s++);
	CHECK(c == 0x29B1);
}

static void test_info_blank(void) {
	reset_flash();
	req_(CMD_BOOT_INFO, NULL, 0);
	CHECK(status() == ST_OK);
	CHECK(rep[2] == BOOT_INFO_LEN);
	CHECK(rep[3] == BOOT_VERSION);
	CHECK(rep[4] == BOOT_PAGE / 2);
	CHECK((rep[5] | rep[6] << 8) == BOOT_APP_MAX);
	CHECK(rep[7] == 0);                  /* not valid */
	CHECK(!boot_app_valid(&F));
	req_(CMD_PING, NULL, 0);
	CHECK(status() == ST_OK && rep[3] == PROTO_VERSION && rep[4] == 0 && rep[5] == 0);
}

static void test_full_write(void) {
	reset_flash();
	make_image(4300);
	req_(CMD_BOOT_ERASE, NULL, 0);
	CHECK(status() == ST_OK);
	CHECK(send_image(4300, -1));
	CHECK(memcmp(flash, image, 4300) == 0);
	CHECK(boot_app_valid(&F));
	uint8_t len[2] = {4300 & 0xFF, 4300 >> 8};
	req_(CMD_BOOT_CRC, len, 2);
	CHECK(status() == ST_OK && rep[2] == 2);
	CHECK((rep[3] | rep[4] << 8) == (image[BOOT_TRAILER + 2] | image[BOOT_TRAILER + 3] << 8));
	req_(CMD_BOOT_INFO, NULL, 0);
	CHECK(rep[7] == 1 && (rep[8] | rep[9] << 8) == 4300);
	req_(CMD_BOOT_RUN, NULL, 0);
	CHECK(status() == ST_OK && S.run == 1);
}

static void test_page_programmed_on_second_half(void) {
	reset_flash();
	uint8_t d[64];
	memset(d, 0x11, 64);
	req_(CMD_BOOT_ERASE, NULL, 0);
	int before = programs;
	CHECK(write_chunk(0, d) == ST_OK);
	CHECK(programs == before);
	CHECK(write_chunk(1, d) == ST_OK);
	CHECK(programs == before + 1);
	CHECK(flash[0] == 0x11 && flash[127] == 0x11);
}

static void test_retry_and_skips(void) {
	reset_flash();
	uint8_t a[64], b[64];
	memset(a, 0xAA, 64);
	memset(b, 0xBB, 64);
	req_(CMD_BOOT_ERASE, NULL, 0);
	CHECK(write_chunk(0, a) == ST_OK);
	CHECK(write_chunk(0, b) == ST_OK);        /* a retry: acked, changes nothing */
	CHECK(write_chunk(1, a) == ST_OK);
	CHECK(flash[0] == 0xAA);
	int p = programs;
	CHECK(write_chunk(1, b) == ST_OK);        /* retry of a page's second half: not programmed again */
	CHECK(programs == p && flash[64] == 0xAA);
	CHECK(write_chunk(3, a) == ST_BAD_ARG);   /* the second half of a page whose first half never came */
	CHECK(write_chunk(0, a) == ST_BAD_ARG);   /* going back is not a retry */
	CHECK(write_chunk(6, a) == ST_OK);        /* a later page */
	CHECK(write_chunk(9, a) == ST_BAD_ARG);   /* mid-page, skipping */
	CHECK(write_chunk(224, a) == ST_BAD_ARG);
	CHECK(write_chunk(255, a) == ST_BAD_ARG);
	uint8_t short_p[10] = {7};
	req_(CMD_BOOT_WRITE, short_p, 10);
	CHECK(status() == ST_BAD_LEN);
}

static void test_interrupted_leaves_invalid(void) {
	reset_flash();
	make_image(4300);
	req_(CMD_BOOT_ERASE, NULL, 0);
	CHECK(send_image(4300, -1));
	CHECK(boot_app_valid(&F));
	/* a second update, cut off at chunk 30: the trailer was erased first */
	make_image(5000);
	req_(CMD_BOOT_ERASE, NULL, 0);
	CHECK(!boot_app_valid(&F));
	CHECK(!send_image(5000, 30));
	CHECK(!boot_app_valid(&F));
	req_(CMD_BOOT_RUN, NULL, 0);
	CHECK(status() == ST_BAD_ARG && S.run == 0);
}

static void test_bad_trailers(void) {
	reset_flash();
	/* a length over the maximum, and a CRC that doesn't match */
	flash[BOOT_TRAILER] = 0xFF; flash[BOOT_TRAILER + 1] = 0x37;
	CHECK(!boot_app_valid(&F));
	flash[BOOT_TRAILER] = 10; flash[BOOT_TRAILER + 1] = 0; flash[BOOT_TRAILER + 2] = 0x12; flash[BOOT_TRAILER + 3] = 0x34;
	CHECK(!boot_app_valid(&F));
	flash[BOOT_TRAILER] = 0; flash[BOOT_TRAILER + 1] = 0;
	CHECK(!boot_app_valid(&F));
	uint8_t len[2] = {0xFF, 0xFF};
	req_(CMD_BOOT_CRC, len, 2);
	CHECK(status() == ST_BAD_ARG);
}

static void test_frames(void) {
	reset_flash();
	uint8_t q[8] = {PROTO_SYNC, CMD_BOOT_INFO, 0, 0};
	boot_handle(q, 4, rep, &S, &F);
	CHECK(status() == ST_BAD_CRC);
	uint8_t one = 1;
	req_(0x05, &one, 1);
	CHECK(status() == ST_BAD_CMD);   /* an application command: not the bootloader's */
	req_(0x7E, NULL, 0);
	CHECK(status() == ST_BAD_CMD);
	CHECK(rep[0] == PROTO_SYNC);
}

int main(void) {
	test_crc();
	test_info_blank();
	test_full_write();
	test_page_programmed_on_second_half();
	test_retry_and_skips();
	test_interrupted_leaves_invalid();
	test_bad_trailers();
	test_frames();
	if (failures) { printf("%d FAILED\n", failures); return 1; }
	printf("test_boot: all passed\n");
	return 0;
}
