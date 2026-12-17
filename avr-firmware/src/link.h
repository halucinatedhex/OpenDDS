/* Software-clocked SPI slave on the ISP pins (PB7 SCK in, PB5 MOSI in, PB6 MISO out).
 * Mode 0, MSB first, polled, no interrupts. Part of cyd-dds, GPL-3.0.
 *
 * Exchange (the CYD is the clock master):
 *  1. CYD raises SCK (attention). AVR raises MISO (ready).
 *  2. CYD lowers SCK. AVR drops MISO (busy) and receives the request frame.
 *  3. AVR processes, then sets MISO = bit 7 of the reply's 0xA5 sync (= 1 = "reply ready").
 *  4. CYD clocks the reply out. AVR ends with MISO low.
 * Every wait for an SCK edge times out after about 2 ms; the frame is then dropped and link_errors counts it. */
#ifndef LINK_H
#define LINK_H
#include <stdint.h>

extern uint16_t link_errors;

void link_init(void);
/* PB7 (SCK) high = the CYD wants attention */
#define link_attention() (PINB & _BV(PB7))
/* Call after link_attention(). Returns the frame length, or 0 on timeout/abort. */
uint8_t link_receive(uint8_t *buf, uint8_t max);
void link_send(const uint8_t *rep, uint8_t n);

#endif
