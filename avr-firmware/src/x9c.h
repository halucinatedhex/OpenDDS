/* X9C503 stepping through the freed button lines: PD2 = U/D (both), PD3 = INC amplitude, PD4 = INC offset.
 * Open-drain only: a line is driven low, or released to the internal pull-up for a high, never driven high,
 * so a pressed button can't short a pin. All lines idle low. CS is tied low on the X9C board.
 * Part of cyd-dds, GPL-3.0. */
#ifndef X9C_H
#define X9C_H
#include <stdint.h>

#define X9C_POT_AMPLITUDE 0
#define X9C_POT_OFFSET    1
#define X9C_DOWN          0
#define X9C_UP            1

void x9c_init(void);
/* count steps of pot (0 = amplitude, 1 = offset) in dir (0 = down, 1 = up). About 20 us per step. */
void x9c_step(uint8_t pot, uint8_t dir, uint8_t count);

#endif
