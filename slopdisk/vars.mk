# Variables of slopdisk. The top Makefile reads every vars.mk before any rules.mk.

SLOPDISK_SOURCES := $(sort $(wildcard slopdisk/*.c))
SLOPDISK         := $(BIN)/slopdisk
SLOPDISK_OBJ     := $(SLOPDISK_SOURCES:%.c=$(OBJ)/%.o)
SLOPDISK_AUDIT   := $(BUILD)/.audit-slopdisk
# The same sources with replaced system calls, for the host test, and that with UBSan traps.
SLOPDISK_STEPS           := $(BIN)/slopdisk-steps
SLOPDISK_STEPS_OBJ       := $(SLOPDISK_SOURCES:%.c=$(OBJ)/tests/%.o) $(OBJ)/tests/slopdisk/steps.o
SLOPDISK_STEPS_UBSAN     := $(BIN)/slopdisk-steps-ubsan
SLOPDISK_STEPS_UBSAN_OBJ := $(SLOPDISK_STEPS_OBJ:$(OBJ)/%=$(OBJ)/ubsan/%)
