# cyd-dds ATmega16 firmware (GPL-3.0, fork of avr_dds_20)
#   make test             host unit tests (Apple clang / cc): link protocol and bootloader
#   make all size         build build/main.hex with avr-gcc
#   make image            build/main.bin, the application image the CYD installs through the bootloader
#   make boot boot-size   build build/boot.hex (the bootloader at 0x3800) and check it fits 2 KB
#   make readfuses        read fuses through the USBasp
# Writing to the chip (flash, fuses, boot-flash) always needs the owner, at the bench.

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

BOOT_SRCS  := src/boot/boot.c src/boot/bootproto.c src/link.c src/proto.c
BOOT_OBJS  := $(BUILD)/boot/boot.o $(BUILD)/boot/bootproto.o $(BUILD)/boot/link.o $(BUILD)/boot/proto.o
BOOT_START := 0x3800
APP_MAX    := 14272

.PHONY: all size test clean readfuses flash fuses image boot boot-size boot-flash

all: $(BUILD)/main.hex $(BUILD)/main.lst

$(BUILD)/%.o: src/%.c $(wildcard src/*.h src/boot/*.h) | $(BUILD)
	@mkdir -p $(dir $@)   # make 3.81 (macOS) also uses this rule for build/boot/*.o
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/main.elf: $(OBJS)
	$(CC) -mmcu=$(MCU) -Wl,--gc-sections $^ -o $@

$(BUILD)/main.hex: $(BUILD)/main.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

$(BUILD)/main.lst: $(BUILD)/main.elf
	$(OBJDUMP) -d -S $< > $@

size: $(BUILD)/main.elf
	$(SIZE) --format=avr --mcu=$(MCU) $<

# ---- the application image for updates through the bootloader ----
image: $(BUILD)/main.bin
	@n=$$(wc -c < $<); echo "main.bin: $$n bytes (max $(APP_MAX))"; test $$n -le $(APP_MAX)

$(BUILD)/main.bin: $(BUILD)/main.elf
	$(OBJCOPY) -O binary -R .eeprom $< $@

# ---- the bootloader ----
$(BUILD)/boot/%.o: src/boot/%.c $(wildcard src/*.h src/boot/*.h) | $(BUILD)/boot
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/boot/%.o: src/%.c $(wildcard src/*.h) | $(BUILD)/boot
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/boot.elf: $(BOOT_OBJS)
	$(CC) -mmcu=$(MCU) -Wl,--gc-sections -Wl,--section-start=.text=$(BOOT_START) $^ -o $@

boot: $(BUILD)/boot.hex

$(BUILD)/boot.hex: $(BUILD)/boot.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

boot-size: $(BUILD)/boot.elf
	@t=$$($(SIZE) -A $< | awk '/^\.text|^\.data/ {s += $$2} END {print s}'); \
	 echo "bootloader: $$t bytes of 2048"; test $$t -le 2048

# ---- host tests ----
test: $(BUILD)/test_proto $(BUILD)/test_boot
	./$(BUILD)/test_proto
	./$(BUILD)/test_boot

$(BUILD)/test_proto: src/proto.c src/proto.h test/test_proto.c | $(BUILD)
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -Isrc src/proto.c test/test_proto.c -o $@

$(BUILD)/test_boot: src/proto.c src/boot/bootproto.c src/boot/bootproto.h test/test_boot.c | $(BUILD)
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -Isrc src/proto.c src/boot/bootproto.c test/test_boot.c -o $@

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

# The one bench visit (docs/install.md): one chip erase, the application with its trailer, the bootloader, then
# hfuse 0xC8 (BOOTRST: start at the bootloader). Only with the owner at the bench.
# One 16 KB image (application with trailer, then the bootloader), written and verified in one pass.
boot-flash: $(BUILD)/full.hex
	@if [ "$(CONFIRM)" != "install-bootloader" ]; then \
		echo "Writes the bootloader and hfuse 0xC8. Re-run with CONFIRM=install-bootloader, at the bench."; exit 1; fi
	$(AVRDUDE) -e -U flash:w:$<:i -U hfuse:w:0xC8:m

$(BUILD)/full.hex: $(BUILD)/main.bin $(BUILD)/boot.elf boot-size
	python3 ../scripts/avr_trailer.py $(BUILD)/main.bin $(BUILD)/app-with-trailer.bin
	$(OBJCOPY) -O binary -R .eeprom $(BUILD)/boot.elf $(BUILD)/boot.bin
	python3 ../scripts/avr_trailer.py --merge $(BUILD)/app-with-trailer.bin $(BUILD)/boot.bin $(BUILD)/full.bin
	$(OBJCOPY) -I binary -O ihex $(BUILD)/full.bin $@

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/boot: | $(BUILD)
	mkdir -p $(BUILD)/boot

clean:
	rm -rf $(BUILD)
