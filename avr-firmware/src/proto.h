/* CYD <-> ATmega16 link protocol: frame checking and command dispatch.
 * Pure C, no AVR headers, so it builds and is tested on the host too.
 *
 * Request: 0xA5, cmd, len, payload[len], crc8   (crc over cmd..payload)
 * Reply:   0xA5, status, len, payload[len], crc8 (crc over status..payload)
 * CRC-8: poly 0x07, init 0x00, not reflected.
 *
 * This file is part of cyd-dds, GPL-3.0 (fork of avr_dds_20).
 */
#ifndef PROTO_H
#define PROTO_H

#include <stdint.h>

#define PROTO_SYNC        0xA5
#define PROTO_VERSION     1
#define FW_MAJOR          0
#define FW_MINOR          2
#define PROTO_MAX_PAYLOAD 65
#define PROTO_MAX_FRAME   (PROTO_MAX_PAYLOAD + 4)
#define PROTO_REPLY_BUF   75

/* status codes */
#define ST_OK      0
#define ST_BAD_CRC 1
#define ST_BAD_CMD 2
#define ST_BAD_LEN 3
#define ST_BAD_ARG 4

/* command codes */
#define CMD_PING       0x01
#define CMD_SET_INC    0x02
#define CMD_SEL_WAVE   0x03
#define CMD_LOAD_TABLE 0x04
#define CMD_RUN        0x05
#define CMD_STOP       0x06
#define CMD_SET_DAC    0x07
#define CMD_SET_HS     0x08
#define CMD_LCD        0x09
#define CMD_STATUS     0x0A
#define CMD_POT_STEP   0x0B
#define CMD_ENTER_BOOT 0x0C   /* reply OK, then reset into the bootloader (EEPROM[511] = 0xB0 asks it to stay) */

#define WAVE_COUNT     7   /* 0 sine, 1 square, 2 triangle, 3 saw, 4 reverse saw, 5 ECG, 6 noise */
#define STATUS_LEN     9   /* running, mode, inc[4] LE, link_errors[2] LE, wave_id */

struct dds_ops {
	void    (*set_inc)(uint32_t inc);
	void    (*sel_wave)(uint8_t id);
	void    (*load_table)(uint8_t off, const uint8_t *d, uint8_t n);
	void    (*run)(uint8_t mode);
	void    (*stop)(uint8_t idle);
	uint8_t (*set_dac)(uint8_t value);           /* 1 = accepted, 0 = refused (running) */
	void    (*set_hs)(uint8_t cs, uint16_t ocr);
	void    (*lcd)(uint8_t row, const char *text16);
	void    (*status)(uint8_t out[STATUS_LEN]);
	void    (*pot_step)(uint8_t pot, uint8_t dir, uint8_t count);
	void    (*enter_boot)(void);                 /* only flags it: the reset happens after the reply is sent */
};

uint8_t crc8(const uint8_t *d, uint8_t n);

/* Check one complete request frame, run it, and build the reply in rep
 * (PROTO_REPLY_BUF bytes). Returns the reply length. */
uint8_t proto_handle(const uint8_t *req, uint8_t n, uint8_t *rep, const struct dds_ops *ops);

#endif
