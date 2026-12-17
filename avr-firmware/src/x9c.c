/* See x9c.h. Part of cyd-dds, GPL-3.0. */
#include <avr/io.h>
#include <util/delay.h>
#include "x9c.h"

#define UD_BIT    PD2
#define INC_A_BIT PD3
#define INC_O_BIT PD4

/* PORT first, then DDR, so the line never passes through "driven high" */
static void line_low(uint8_t bit) {
	PORTD &= (uint8_t)~_BV(bit);
	DDRD |= _BV(bit);
}

static void line_release(uint8_t bit) {
	DDRD &= (uint8_t)~_BV(bit);
	PORTD |= _BV(bit);
}

void x9c_init(void) {
	line_low(UD_BIT);
	line_low(INC_A_BIT);
	line_low(INC_O_BIT);
}

void x9c_step(uint8_t pot, uint8_t dir, uint8_t count) {
	uint8_t inc = (pot == X9C_POT_OFFSET) ? INC_O_BIT : INC_A_BIT;
	if (dir == X9C_UP) line_release(UD_BIT); else line_low(UD_BIT);
	_delay_us(10);
	while (count--) {
		line_release(inc);          /* rises through the pull-up */
		_delay_us(10);
		line_low(inc);              /* falling edge = one step */
		_delay_us(10);
	}
	line_low(UD_BIT);
}
