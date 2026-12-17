/* Built-in wave tables in flash. Part of cyd-dds, GPL-3.0. */
#ifndef WAVETABLES_H
#define WAVETABLES_H
#include <stdint.h>
#include <avr/pgmspace.h>

#define WAVE_TABLES 7
#define WAVE_NOISE  6     /* noise uses randomSignalOut */
#define WAVE_CUSTOM 0xFF  /* table loaded with LOAD_TABLE */

extern const uint8_t * const WAVES[WAVE_TABLES] PROGMEM;

#endif
