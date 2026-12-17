/* See hs.h. Part of cyd-dds, GPL-3.0. */
#include <avr/io.h>
#include "hs.h"

void hs_set(uint8_t cs, uint16_t ocr) {
	TCCR1B = 0;                         /* stop */
	TCCR1A = 0;                         /* disconnect OC1A: PD5 back under PORTD control */
	PORTD &= (uint8_t)~_BV(PD5);
	DDRD |= _BV(PD5);
	if (cs == 0) return;
	OCR1A = ocr;
	TCNT1 = 0;
	TCCR1A = _BV(COM1A0);               /* toggle OC1A on compare match */
	TCCR1B = (uint8_t)(_BV(WGM12) | (cs & 0x07));   /* CTC on OCR1A, prescaler */
}
