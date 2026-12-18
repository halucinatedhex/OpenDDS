/* ATmega16 bootloader at 0x3800 (2 KB boot section; hfuse 0xC8 = BOOTRST on, BOOTSZ 1024 words).
 * After any reset it starts the application if the application's trailer is valid, SCK (PB7) is low and the
 * application didn't ask it to stay (EEPROM[511] = 0xB0, from ENTER_BOOT). "SCK high" means held high for 50 ms:
 * an ordinary link transaction raises SCK for about a millisecond, and must not keep the bootloader. Otherwise it serves the link with
 * the BOOT_ commands of bootproto.h, so the CYD can write a new application. Part of cyd-dds, GPL-3.0.
 *
 * Recovery: an interrupted update leaves the trailer erased, so the bootloader stays. For an application that is
 * valid but hangs, hold SCK high while powering the DDS board up. The USBasp is the last resort. */
#include <avr/boot.h>
#include <avr/eeprom.h>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>
#include <util/delay.h>
#include "boot/bootproto.h"
#include "link.h"
#include "proto.h"

#define BOOT_STAY_ADDR ((uint8_t *)511)
#define BOOT_STAY      0xB0

static void page_write(uint16_t addr, const uint8_t *d) {
	eeprom_busy_wait();
	boot_page_erase(addr);
	boot_spm_busy_wait();
	for (uint8_t i = 0; i < BOOT_PAGE; i += 2) boot_page_fill(addr + i, (uint16_t)(d[i] | (d[i + 1] << 8)));
	boot_page_write(addr);
	boot_spm_busy_wait();
	boot_rww_enable();
}

static uint8_t read(uint16_t addr) { return pgm_read_byte(addr); }

static const struct boot_flash FLASH = {page_write, read};

static uint8_t sck_held(void) {
	for (uint8_t i = 0; i < 100; i++) {
		if (!(PINB & _BV(PB7))) return 0;
		_delay_us(500);
	}
	return 1;
}

static void start_app(void) {
	boot_rww_enable();
	DDRB = 0;
	PORTB = 0;
	cli();
	((void (*)(void))0)();
}

int main(void) {
	MCUCSR = 0;
	wdt_disable();
	link_init();
	DDRA = 0xFF;
	PORTA = 0x80;   /* DAC mid-scale while updating */
	uint8_t stay = eeprom_read_byte(BOOT_STAY_ADDR) == BOOT_STAY;
	if (stay) eeprom_write_byte(BOOT_STAY_ADDR, 0xFF);
	if (!stay && !sck_held() && boot_app_valid(&FLASH)) start_app();

	static struct boot_state s;
	static uint8_t req[PROTO_MAX_FRAME], rep[PROTO_REPLY_BUF];
	boot_init(&s);
	for (;;) {
		if (!link_attention()) continue;
		uint8_t n = link_receive(req, sizeof req);
		if (!n) continue;
		link_send(rep, boot_handle(req, n, rep, &s, &FLASH));
		if (s.run) start_app();
	}
}
