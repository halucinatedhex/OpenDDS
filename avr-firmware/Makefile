# cyd-dds ATmega16 firmware (GPL-3.0, fork of avr_dds_20)
#   make test     host unit tests (Apple clang / cc)

HOSTCC  ?= cc
BUILD   := build

.PHONY: test clean

test: $(BUILD)/test_proto
	./$(BUILD)/test_proto

$(BUILD)/test_proto: src/proto.c src/proto.h test/test_proto.c | $(BUILD)
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -Isrc src/proto.c test/test_proto.c -o $@

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
