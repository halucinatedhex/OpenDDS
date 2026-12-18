/* ATmega16 bootloader: frame handling, pure C so it is host-tested (test/test_boot.c) like proto.c.
 * Part of cyd-dds, GPL-3.0.
 *
 * Flash: application 0x0000-0x37FF (14336 bytes), bootloader 0x3800-0x3FFF (2 KB, hfuse 0xC8).
 * The application area's last 4 bytes are its trailer: length u16 LE, CRC-16/CCITT-FALSE u16 LE over
 * flash[0..length). The CYD writes the trailer last (chunk 223), after erasing it first, so an interrupted
 * update always leaves the application invalid and the bootloader in charge.
 *
 * Commands (the link framing of proto.h):
 *   PING        0x01  -> [PROTO_VERSION, 0, 0]: version 0.0 means "the bootloader, waiting"
 *   BOOT_INFO   0x20  -> [boot version, page size/2, app max u16, app valid, trailer len u16, trailer crc u16]
 *   BOOT_ERASE  0x21  erases the trailer's page; the next chunk expected is 0
 *   BOOT_WRITE  0x22  [chunk, 64 bytes]: chunk == next, or an even chunk past next when next is even (a later
 *                     page). next-1 again is a retry: acked, nothing changes. A page (two chunks) is programmed
 *                     when its second half arrives.
 *   BOOT_CRC    0x23  [len u16] -> [crc u16] over flash[0..len)
 *   BOOT_RUN    0x24  if the application is valid: OK, then it starts; else BAD_ARG */
#ifndef BOOTPROTO_H
#define BOOTPROTO_H

#include <stdint.h>

#define BOOT_VERSION     1
#define BOOT_APP_SIZE    14336u
#define BOOT_PAGE        128u
#define BOOT_CHUNK       64u
#define BOOT_CHUNKS      (BOOT_APP_SIZE / BOOT_CHUNK)          /* 224 */
#define BOOT_TRAILER     (BOOT_APP_SIZE - 4u)                  /* 0x37FC */
#define BOOT_APP_MAX     (BOOT_APP_SIZE - BOOT_CHUNK)          /* 14272: the last chunk holds the trailer */

#define CMD_BOOT_INFO    0x20
#define CMD_BOOT_ERASE   0x21
#define CMD_BOOT_WRITE   0x22
#define CMD_BOOT_CRC     0x23
#define CMD_BOOT_RUN     0x24
#define BOOT_INFO_LEN    9

struct boot_flash {
	void    (*page_write)(uint16_t addr, const uint8_t *data);   /* erase and program one 128-byte page */
	uint8_t (*read)(uint16_t addr);
};

struct boot_state {
	uint8_t page[BOOT_PAGE];
	uint8_t next;            /* the next chunk expected */
	uint8_t run;             /* set by BOOT_RUN: start the application after the reply */
};

uint16_t crc16_update(uint16_t crc, uint8_t b);   /* CRC-16/CCITT-FALSE, init 0xFFFF; "123456789" -> 0x29B1 */
uint16_t boot_crc(const struct boot_flash *f, uint16_t len);
uint8_t  boot_app_valid(const struct boot_flash *f);
void     boot_init(struct boot_state *s);
uint8_t  boot_handle(const uint8_t *req, uint8_t n, uint8_t *rep, struct boot_state *s, const struct boot_flash *f);

#endif
