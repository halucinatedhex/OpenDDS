// Installing an ATmega16 application through its bootloader (avr-firmware/src/boot/bootproto.h): ENTER_BOOT,
// erase the trailer, write the image a page at a time (a chunk retried after a lost reply is harmless), write the
// trailer last, check the CRC, run it. Host-tested against the real bootloader code (test_avrupd).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <functional>
#include <string>
#include "pots.h"   // LinkFn

namespace avrupd {

constexpr uint16_t APP_SIZE = 14336, APP_MAX = 14272, PAGE = 128, CHUNK = 64;
constexpr uint8_t CMD_ENTER_BOOT = 0x0C, CMD_BOOT_INFO = 0x20, CMD_BOOT_ERASE = 0x21, CMD_BOOT_WRITE = 0x22,
                  CMD_BOOT_CRC = 0x23, CMD_BOOT_RUN = 0x24;

uint16_t crc16(const uint8_t *d, size_t n);   // CRC-16/CCITT-FALSE, init 0xFFFF

struct Env {
	LinkFn link;
	std::function<void(uint32_t ms)> sleep;
	std::function<void(int pct)> progress;   // optional
};

// true when the new application is running (it answered PING with a version other than 0.0)
bool run(const uint8_t *img, size_t n, const Env &env, std::string *why);

}  // namespace avrupd
