// Link master: software SPI to the ATmega16 over the JP10 ISP pins.
// GPIO22 = SCK (out, 10k pull-down), GPIO27 = MOSI (out), GPIO35 = MISO (in, via 10k/20k divider).
// Handshake and frame format: see avr-firmware/src/link.h.
#pragma once
#include "proto.h"

void link_init();
// One command. Retries up to 3 times on NO_ACK/BAD_REPLY, except POT_STEP (never retried:
// its steps may already have happened). 1 ms ack timeout, 100 ms reply timeout.
proto::LinkErr link_transact(uint8_t cmd, const uint8_t *payload, size_t n, proto::Reply *r);
unsigned link_error_count();   // failed attempts since boot
// Test only: attention, then 3 bytes of a 9-byte frame, then silence for 5 ms (the AVR's 2 ms edge
// timeout must drop the frame and resume). False if the AVR never acknowledged.
bool link_abort_test();
