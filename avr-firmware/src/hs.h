/* HS square output on PD5 (OC1A): Timer1 CTC, toggle on compare.
 * f = 16 MHz / (2 * N * (ocr + 1)), N = 1, 8, 64, 256, 1024 for cs = 1..5; cs = 0 stops it with PD5 low.
 * Part of cyd-dds, GPL-3.0. */
#ifndef HS_H
#define HS_H
#include <stdint.h>
void hs_set(uint8_t cs, uint16_t ocr);
#endif
