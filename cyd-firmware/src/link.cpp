#include "link.h"
#include <Arduino.h>
#include <rom/ets_sys.h>

using namespace proto;

static constexpr int PIN_SCK = 22;
static constexpr int PIN_MOSI = 27;
static constexpr int PIN_MISO = 35;
static constexpr uint32_t HALF_BIT_US = 5;
static constexpr uint32_t ACK_TIMEOUT_US = 1000;
static constexpr uint32_t REPLY_TIMEOUT_US = 100000;
static constexpr uint32_t RECOVER_MS = 5;   // > the AVR's 2 ms edge timeout, so it is idle again
static constexpr int RETRIES = 3;

static unsigned errors;

void link_init() {
	pinMode(PIN_SCK, OUTPUT);
	digitalWrite(PIN_SCK, LOW);
	pinMode(PIN_MOSI, OUTPUT);
	digitalWrite(PIN_MOSI, LOW);
	pinMode(PIN_MISO, INPUT);
}

unsigned link_error_count() { return errors; }

static bool wait_miso(int level, uint32_t timeout_us) {
	uint32_t t0 = micros();
	while (digitalRead(PIN_MISO) != level)
		if (micros() - t0 > timeout_us) return false;
	return true;
}

// Mode 0, MSB first: data set while SCK low, sampled by both sides on the rising edge.
// Interrupts are masked for one byte (~80 us) so a half-bit is never stretched past the AVR's timeout.
static uint8_t xfer(uint8_t out) {
	uint8_t in = 0;
	portDISABLE_INTERRUPTS();
	for (int i = 0; i < 8; i++) {
		digitalWrite(PIN_MOSI, (out & 0x80) ? HIGH : LOW);
		out <<= 1;
		ets_delay_us(HALF_BIT_US);
		digitalWrite(PIN_SCK, HIGH);
		ets_delay_us(HALF_BIT_US);
		in = (uint8_t)((in << 1) | (digitalRead(PIN_MISO) ? 1 : 0));
		digitalWrite(PIN_SCK, LOW);
	}
	portENABLE_INTERRUPTS();
	return in;
}

static LinkErr attempt(const uint8_t *frame, size_t n, Reply *r) {
	// Attention: SCK high, the AVR answers MISO high (ready); SCK low, it answers MISO low (busy).
	digitalWrite(PIN_SCK, HIGH);
	bool ack = wait_miso(HIGH, ACK_TIMEOUT_US);
	digitalWrite(PIN_SCK, LOW);
	if (!ack || !wait_miso(LOW, ACK_TIMEOUT_US)) return LINK_NO_ACK;

	for (size_t i = 0; i < n; i++) xfer(frame[i]);
	digitalWrite(PIN_MOSI, LOW);

	// MISO high = reply ready (it is also bit 7 of the reply's 0xA5 sync byte)
	if (!wait_miso(HIGH, REPLY_TIMEOUT_US)) return LINK_NO_REPLY;
	uint8_t buf[MAX_FRAME];
	for (int i = 0; i < 3; i++) buf[i] = xfer(0);
	if (buf[0] != SYNC || buf[2] > MAX_PAYLOAD) return LINK_BAD_REPLY;
	size_t total = buf[2] + 4u;
	for (size_t i = 3; i < total; i++) buf[i] = xfer(0);
	return parse_reply(buf, total, r) == REPLY_OK ? LINK_OK : LINK_BAD_REPLY;
}

bool link_abort_test() {
	digitalWrite(PIN_SCK, HIGH);
	bool ack = wait_miso(HIGH, ACK_TIMEOUT_US);
	digitalWrite(PIN_SCK, LOW);
	if (!ack || !wait_miso(LOW, ACK_TIMEOUT_US)) return false;
	xfer(SYNC);
	xfer(CMD_SET_INC);
	xfer(4);                 // promises 4 payload bytes + crc that never come
	digitalWrite(PIN_MOSI, LOW);
	delay(5);
	return true;
}

LinkErr link_transact(uint8_t cmd, const uint8_t *payload, size_t n, Reply *r) {
	uint8_t frame[MAX_FRAME];
	size_t len = build_request(cmd, payload, n, frame);
	if (len == 0) return LINK_BAD_REPLY;
	int tries = (cmd == CMD_POT_STEP) ? 1 : 1 + RETRIES;
	LinkErr e = LINK_NO_ACK;
	for (int t = 0; t < tries; t++) {
		e = attempt(frame, len, r);
		if (e == LINK_OK) return e;
		errors++;
		delay(RECOVER_MS);
		if (e == LINK_NO_REPLY) break;   // the AVR got a frame and went quiet: don't resend
	}
	return e;
}
