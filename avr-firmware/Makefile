# cyd-dds ATmega16 firmware (GPL-3.0, fork of avr_dds_20)
#   make test       host unit tests (Apple clang / cc)
#   make all size   build build/main.hex with avr-gcc
#   make readfuses  read fuses through the USBasp

AVRBIN  ?= $(HOME)/.platformio/packages/toolchain-atmelavr/bin
CC      := $(AVRBIN)/avr-gcc
OBJCOPY := $(AVRBIN)/avr-objcopy
OBJDUMP := $(AVRBIN)/avr-objdump
SIZE    := $(AVRBIN)/avr-size
HOSTCC  ?= cc
MCU     := atmega16
F_CPU   := 16000000UL
BUILD   := build
AVRDUDE := avrdude -p m16 -c usbasp

SRCS    := src/main.c src/proto.c src/link.c src/hs.c src/x9c.c src/wavetables.c src/lcd_lib.c
OBJS    := $(SRCS:src/%.c=$(BUILD)/%.o)
CFLAGS  := -mmcu=$(MCU) -DF_CPU=$(F_CPU) -Os -std=gnu99 -Wall -Wextra -Wno-unused-parameter \
           -funsigned-char -ffunction-sections -fdata-sections -Isrc

.PHONY: all size test clean readfuses flash fuses

all: $(BUILD)/main.hex $(BUILD)/main.lst

$(BUILD)/%.o: src/%.c $(wildcard src/*.h) | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/main.elf: $(OBJS)
	$(CC) -mmcu=$(MCU) -Wl,--gc-sections $^ -o $@

$(BUILD)/main.hex: $(BUILD)/main.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

$(BUILD)/main.lst: $(BUILD)/main.elf
	$(OBJDUMP) -d -S $< > $@

size: $(BUILD)/main.elf
	$(SIZE) --format=avr --mcu=$(MCU) $<

test: $(BUILD)/test_proto
	./$(BUILD)/test_proto

$(BUILD)/test_proto: src/proto.c src/proto.h test/test_proto.c | $(BUILD)
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -Isrc src/proto.c test/test_proto.c -o $@

readfuses:
	$(AVRDUDE) -U lfuse:r:-:h -U hfuse:r:-:h -U lock:r:-:h

# Writing erases the chip, and this chip's stock firmware is read-locked (no backup possible).
# lfuse 0x3F: external crystal, BOD enabled at 4.0 V. hfuse 0xC9: JTAG off, SPI on, CKOPT on (16 MHz crystal).
define confirm_erase
	@if [ "$(CONFIRM)" != "erase-stock" ]; then \
		echo "This erases the locked stock firmware permanently. Re-run with CONFIRM=erase-stock."; exit 1; fi
endef

flash: $(BUILD)/main.hex
	$(confirm_erase)
	$(AVRDUDE) -U flash:w:$<:i

fuses:
	$(confirm_erase)
	$(AVRDUDE) -U lfuse:w:0x3F:m -U hfuse:w:0xC9:m

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
