HOSTCC ?= gcc
CFLAGS ?= -std=c11 -O2 -g -Wall -Wextra -Werror -pedantic
BUILD ?= build

.PHONY: test clean

test: $(BUILD)/test_lighting
	./$(BUILD)/test_lighting

$(BUILD)/test_lighting: lighting.c lighting.h test_lighting.c | $(BUILD)
	$(HOSTCC) $(CFLAGS) lighting.c test_lighting.c -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
