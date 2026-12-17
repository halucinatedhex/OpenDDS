/* Cycle-counted DDS output loops, from avr_dds_20 main.c (GPL-3.0), originally from
 * http://www.myplace.nu/avr/minidds/. Each loop writes one sample to PORTA per pass and
 * exits when SCK (PB7) is high: the CYD raising SCK is the link's "attention" signal.
 * The exit test was `sbis SPCR, 2` (1 cycle); `sbis PINB, 7` is also 1 cycle, so timing is unchanged.
 *
 * Accumulator: r17 (LSB), r18, r19, ZL (MSB = table index). The table must be 256-byte aligned.
 * Z is declared in/out ("+z") because the loops modify ZL. Part of cyd-dds, GPL-3.0. */
#ifndef DDS_LOOPS_H
#define DDS_LOOPS_H

#include <avr/io.h>
#include <stdint.h>

#define LOOP_CYCLES      10
#define LOOP_SYNC_CYCLES 15

/* 10 cycles per sample */
static inline void signalOut(const uint8_t *signal, uint8_t ad3, uint8_t ad2, uint8_t ad1, uint8_t ad0)
{
	const uint8_t *z = signal;
	asm volatile(
		"eor r17, r17 			; r17<-0"			"\n\t"
		"eor r18, r18 			; r18<-0"			"\n\t"
		"eor r19, r19 			; r19<-0"			"\n\t"
		"1:"								"\n\t"
		"add r17, %[ad0]		; 1 cycle"			"\n\t"
		"adc r18, %[ad1]		; 1 cycle"			"\n\t"
		"adc r19, %[ad2]		; 1 cycle"			"\n\t"
		"adc %A[sig], %[ad3]		; 1 cycle"			"\n\t"
		"ld __tmp_reg__, Z 		; 2 cycles" 			"\n\t"
		"out %[out], __tmp_reg__	; 1 cycle"			"\n\t"
		"sbis %[cond], 7		; 1 cycle if no skip" 		"\n\t"
		"rjmp 1b			; 2 cycles. Total 10 cycles"	"\n\t"
		: [sig] "+z"(z)
		: [ad0] "r"(ad0), [ad1] "r"(ad1), [ad2] "r"(ad2), [ad3] "r"(ad3),
		  [out] "I"(_SFR_IO_ADDR(PORTA)),
		  [cond] "I"(_SFR_IO_ADDR(PINB))
		: "r17", "r18", "r19"
	);
}

/* 15 cycles per sample; PD5 high for the first half of each table period (sync pulse) */
static inline void signalWithSyncOut(const uint8_t *signal, uint8_t ad3, uint8_t ad2, uint8_t ad1, uint8_t ad0)
{
	const uint8_t *z = signal;
	asm volatile(
		"eor r17, r17 			; r17<-0"			"\n\t"
		"eor r18, r18 			; r18<-0"			"\n\t"
		"eor r19, r19 			; r19<-0"			"\n\t"
		"1:"								"\n\t"
		"add r17, %[ad0]		; 1 cycle"			"\n\t"
		"adc r18, %[ad1]		; 1 cycle"			"\n\t"
		"adc r19, %[ad2]		; 1 cycle"			"\n\t"
		"adc %A[sig], %[ad3]		; 1 cycle"			"\n\t"
		"ld __tmp_reg__, Z 		; 2 cycles" 			"\n\t"
		"out %[out], __tmp_reg__	; 1 cycle"			"\n\t"
		"sbrc r30, 7			; 5 cycles together"		"\n\t"
		"cbi %[sync], 5			; "				"\n\t"
		"sbrs r30, 7			; "				"\n\t"
		"sbi %[sync], 5			; "				"\n\t"
		"sbis %[cond], 7		; 1 cycle if no skip" 		"\n\t"
		"rjmp 1b			; 2 cycles. Total 15 cycles"	"\n\t"
		: [sig] "+z"(z)
		: [ad0] "r"(ad0), [ad1] "r"(ad1), [ad2] "r"(ad2), [ad3] "r"(ad3),
		  [out] "I"(_SFR_IO_ADDR(PORTA)),
		  [sync] "I"(_SFR_IO_ADDR(PORTD)),
		  [cond] "I"(_SFR_IO_ADDR(PINB))
		: "r17", "r18", "r19"
	);
}

/* Noise: walks the random table, jumping every 251 samples. 10/11 cycles per sample. */
static inline void randomSignalOut(const uint8_t *signal)
{
	const uint8_t *z = signal;
	asm volatile(
		"ldi r18, 252"							"\n\t"
		"mov r19, r18"							"\n\t"
		"1:"								"\n\t"
		"ld __tmp_reg__, Z 		; 2 c" 				"\n\t"
		"out %[out], __tmp_reg__	; 1 c"				"\n\t"
		"inc r30			; 1 c"				"\n\t"
		"dec r19			; 1 c"				"\n\t"
		"brne 2f			; 1/2 c"			"\n\t"
		"mov r19, r18			; 1 c"				"\n\t"
		"mov r30, __tmp_reg__		; 1 c"				"\n\t"
		"2:"								"\n\t"
		"sbis %[cond], 7		; 1 c"		 		"\n\t"
		"rjmp 1b			; 2 c. Total 10/11 cycles"	"\n\t"
		: [sig] "+z"(z)
		: [out] "I"(_SFR_IO_ADDR(PORTA)),
		  [cond] "I"(_SFR_IO_ADDR(PINB))
		: "r18", "r19"
	);
}

#endif
