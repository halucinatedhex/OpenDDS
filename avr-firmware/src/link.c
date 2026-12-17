/* Software SPI slave for the CYD link. See link.h. Part of cyd-dds, GPL-3.0. */
#include <avr/io.h>
#include "link.h"
#include "proto.h"

uint16_t link_errors;

/* ~2 ms: each poll iteration is about 8 cycles at 16 MHz */
#define EDGE_TIMEOUT 4000u

#define MISO_HIGH() (PORTB |= _BV(PB6))
#define MISO_LOW()  (PORTB &= (uint8_t)~_BV(PB6))

void link_init(void) {
	DDRB &= (uint8_t)~(_BV(PB5) | _BV(PB7));   /* MOSI, SCK in, no pull-ups (CYD side has a pull-down on SCK) */
	PORTB &= (uint8_t)~(_BV(PB5) | _BV(PB7));
	MISO_LOW();
	DDRB |= _BV(PB6);
}

/* Wait until SCK equals level (0/1). Returns 1, or 0 on timeout. */
static uint8_t wait_sck(uint8_t level) {
	uint16_t n = EDGE_TIMEOUT;
	if (level) {
		while (!(PINB & _BV(PB7))) if (--n == 0) return 0;
	} else {
		while (PINB & _BV(PB7)) if (--n == 0) return 0;
	}
	return 1;
}

/* Receive one byte, sampling MOSI on each rising edge. Returns -1 on timeout. */
static int16_t rx_byte(void) {
	uint8_t b = 0;
	for (uint8_t i = 0; i < 8; i++) {
		if (!wait_sck(1)) return -1;
		b = (uint8_t)((b << 1) | ((PINB & _BV(PB5)) ? 1 : 0));
		if (!wait_sck(0)) return -1;
	}
	return b;
}

static uint8_t fail(void) {
	link_errors++;
	MISO_LOW();
	return 0;
}

uint8_t link_receive(uint8_t *buf, uint8_t max) {
	MISO_HIGH();                          /* ready */
	if (!wait_sck(0)) return fail();      /* CYD saw ready and lowered SCK */
	MISO_LOW();                           /* busy until the reply is ready */
	for (uint8_t i = 0; i < 3; i++) {     /* sync, cmd, len */
		int16_t b = rx_byte();
		if (b < 0) return fail();
		buf[i] = (uint8_t)b;
	}
	if (buf[0] != PROTO_SYNC || buf[2] > PROTO_MAX_PAYLOAD || (uint8_t)(buf[2] + 4) > max) return fail();
	uint8_t n = (uint8_t)(buf[2] + 4);
	for (uint8_t i = 3; i < n; i++) {     /* payload + crc */
		int16_t b = rx_byte();
		if (b < 0) return fail();
		buf[i] = (uint8_t)b;
	}
	return n;
}

void link_send(const uint8_t *rep, uint8_t n) {
	for (uint8_t i = 0; i < n; i++) {
		uint8_t b = rep[i];
		for (uint8_t bit = 0; bit < 8; bit++) {
			if (b & 0x80) MISO_HIGH(); else MISO_LOW();
			b = (uint8_t)(b << 1);
			if (!wait_sck(1) || !wait_sck(0)) { fail(); return; }
		}
	}
	MISO_LOW();
}
