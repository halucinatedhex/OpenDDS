/* cyd-dds ATmega16 firmware: a minimal DDS waveform engine controlled by the CYD over the JP10 ISP pins.
 * Fork of avr_dds_20 (https://github.com/dev26th/avr_dds_20), GPL-3.0. Menus, buttons, EEPROM settings and
 * sweep are removed; the CYD owns all state and the UI. */
#include <avr/eeprom.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>
#include <string.h>
#include "proto.h"
#include "link.h"
#include "dds_loops.h"
#include "wavetables.h"
#include "hs.h"
#include "x9c.h"
#include "lcd_lib.h"

/* 256-byte aligned so the loops can index it with ZL alone */
static uint8_t signalBuffer[256] __attribute__((aligned(256))) __attribute__((section(".noinit")));

static uint8_t  running;
static uint8_t  run_mode;          /* 0 plain, 1 with HS sync */
static uint32_t phase_inc;
static uint8_t  wave_id;

static void op_set_inc(uint32_t inc) { phase_inc = inc; }

static void op_sel_wave(uint8_t id) {
	memcpy_P(signalBuffer, (const uint8_t *)pgm_read_word(&WAVES[id]), sizeof signalBuffer);
	wave_id = id;
}

static void op_load_table(uint8_t off, const uint8_t *d, uint8_t n) {
	memcpy(&signalBuffer[off], d, n);
	wave_id = WAVE_CUSTOM;
}

static void op_run(uint8_t mode) {
	if (mode == 1) hs_set(0, 0);   /* the sync loop drives PD5 itself */
	run_mode = mode;
	running = 1;
}

static void op_stop(uint8_t idle) {
	running = 0;
	PORTA = idle;
}

static uint8_t op_set_dac(uint8_t value) {
	if (running) return 0;
	PORTA = value;
	return 1;
}

static void op_set_hs(uint8_t cs, uint16_t ocr) { hs_set(cs, ocr); }

static void op_lcd(uint8_t row, const char *text16) {
	LCDGotoXY(0, row);
	LCDstring(text16, 16);
}

static void op_status(uint8_t out[STATUS_LEN]) {
	out[0] = running;
	out[1] = run_mode;
	out[2] = (uint8_t)phase_inc;
	out[3] = (uint8_t)(phase_inc >> 8);
	out[4] = (uint8_t)(phase_inc >> 16);
	out[5] = (uint8_t)(phase_inc >> 24);
	out[6] = (uint8_t)link_errors;
	out[7] = (uint8_t)(link_errors >> 8);
	out[8] = wave_id;
}

static void op_pot_step(uint8_t pot, uint8_t dir, uint8_t count) { x9c_step(pot, dir, count); }

static uint8_t boot_requested;
static void op_enter_boot(void) { boot_requested = 1; }

/* The bootloader (0x3800, hfuse 0xC8) starts after any reset; EEPROM[511] = 0xB0 asks it to stay and take an
 * update instead of starting this application again. Without a bootloader the reset just restarts us. */
#define BOOT_STAY_ADDR ((uint8_t *)511)
#define BOOT_STAY      0xB0
static void enter_boot(void) {
	running = 0;
	PORTA = 0x80;
	eeprom_write_byte(BOOT_STAY_ADDR, BOOT_STAY);
	eeprom_busy_wait();
	wdt_enable(WDTO_15MS);
	for (;;) {}
}

static const struct dds_ops OPS = {
	op_set_inc, op_sel_wave, op_load_table, op_run, op_stop,
	op_set_dac, op_set_hs, op_lcd, op_status, op_pot_step, op_enter_boot
};

static void transaction(void) {
	uint8_t req[PROTO_MAX_FRAME];
	uint8_t rep[PROTO_REPLY_BUF];
	uint8_t n = link_receive(req, sizeof req);
	if (n == 0) return;
	link_send(rep, proto_handle(req, n, rep, &OPS));
	if (boot_requested) enter_boot();
}

/* Runs until the CYD raises SCK */
static void output(void) {
	uint8_t a0 = (uint8_t)phase_inc, a1 = (uint8_t)(phase_inc >> 8);
	uint8_t a2 = (uint8_t)(phase_inc >> 16), a3 = (uint8_t)(phase_inc >> 24);
	if (wave_id == WAVE_NOISE)
		randomSignalOut(signalBuffer);
	else if (run_mode == 1)
		signalWithSyncOut(signalBuffer, a3, a2, a1, a0);
	else
		signalOut(signalBuffer, a3, a2, a1, a0);
}

static void init(void) {
	DDRA = 0xFF;
	PORTA = 0x80;                                   /* DAC mid-scale */
	PORTB |= _BV(PB0) | _BV(PB1) | _BV(PB2) | _BV(PB3) | _BV(PB4);   /* unused: pull-ups */
	link_init();
	PORTD |= _BV(PD0) | _BV(PD1) | _BV(PD6) | _BV(PD7);              /* UART pads + unused: pull-ups */
	x9c_init();                                     /* PD2-PD4 low */
	hs_set(0, 0);                                   /* PD5 low */
	LCDinit();
	LCDclr();
	LCDGotoXY(0, 0); LCDstring("CYD-DDS v0.2    ", 16);
	LCDGotoXY(0, 1); LCDstring("waiting for CYD ", 16);
	op_sel_wave(0);
}

int main(void) {
	init();
	for (;;) {
		if (running) output();
		if (link_attention()) transaction();
	}
}
