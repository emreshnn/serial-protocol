CC       := gcc
BUILD    := build
DEPS     := $(BUILD)/deps
UNITY    := $(DEPS)/unity/src
UTILS    := $(DEPS)/embedded-c-utils
UTILS_REV := 48fd9b99fd2dfcc37efa1c572b420f5be16cd053
EXE      := $(if $(filter Windows_NT,$(OS)),.exe,)

CFLAGS   := -std=c99 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
            -Iinclude -I$(UTILS)/include
SRCS     := $(wildcard src/*.c)
LIB_SRCS := $(UTILS)/src/crc.c $(UTILS)/src/ringbuf.c
TESTS    := $(patsubst tests/%.c,$(BUILD)/%$(EXE),$(wildcard tests/test_*.c))

ARM_CC    := arm-none-eabi-gcc
ARM_FLAGS := -std=c99 -mcpu=cortex-m4 -mthumb -Os -ffunction-sections \
             -Wall -Wextra -Wconversion -Werror -Iinclude -I$(UTILS)/include

.PHONY: test demo check arm clean

test: $(TESTS)
	@for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%$(EXE): tests/%.c $(SRCS) $(DEPS)/.fetched
	$(CC) $(CFLAGS) -I$(UNITY) $< $(SRCS) $(LIB_SRCS) $(DEPS)/unity.o -o $@

# Simulate two devices on a noisy wire, e.g. "make demo BER=0.005".
BER ?= 0.001
demo: $(SRCS) $(DEPS)/.fetched
	$(CC) $(CFLAGS) demo/main.c $(SRCS) $(LIB_SRCS) -o $(BUILD)/demo$(EXE)
	./$(BUILD)/demo$(EXE) $(BER)

# Dependencies are pinned to exact revisions, not copied into the repo.
$(DEPS)/.fetched:
	git -c advice.detachedHead=false clone --quiet --depth 1 --branch v2.6.0 https://github.com/ThrowTheSwitch/Unity.git $(DEPS)/unity
	git clone --quiet https://github.com/emreshnn/embedded-c-utils.git $(UTILS)
	git -C $(UTILS) -c advice.detachedHead=false checkout --quiet $(UTILS_REV)
	$(CC) -std=c99 -c $(UNITY)/unity.c -o $(DEPS)/unity.o
	touch $@

# Static analysis with MISRA C:2012. Deviations are listed in the README.
CPPCHECK ?= cppcheck
check: $(DEPS)/.fetched
	$(CPPCHECK) --enable=warning,style,performance,portability --std=c99 \
	         --addon=misra --suppress=misra-c2012-2.5 --suppress=misra-c2012-8.7 \
	         --error-exitcode=1 --inline-suppr -q -Iinclude -I$(UTILS)/include src

arm: $(DEPS)/.fetched
	@mkdir -p $(BUILD)/arm
	@for f in $(SRCS); do $(ARM_CC) $(ARM_FLAGS) -c $$f -o $(BUILD)/arm/$$(basename $$f .c).o || exit 1; done
	arm-none-eabi-size -t $(BUILD)/arm/*.o

clean:
	rm -rf $(BUILD)
