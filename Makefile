#=============================================================
#  NSMBW-3DS — 3DS homebrew build (libctru / devkitPro)
#
#    make         -> build/nsmbw3ds.elf + build/nsmbw3ds.3dsx
#    make clean   -> remove build/
#
#  Needs devkitPro at /opt/devkitPro (devkitARM + libctru).
#  Self-contained: libctru ships no Makefile template, so the
#  rules live here.
#=============================================================

export DEVKITPRO ?= /opt/devkitPro
DEVKITARM := $(DEVKITPRO)/devkitARM
TOOLS     := $(DEVKITPRO)/tools/bin

TARGET := nsmbw3ds
BUILD  := build

SOURCES := source/main.c
OBJECTS := $(patsubst source/%.c,$(BUILD)/%.o,$(SOURCES))

CC      := $(DEVKITARM)/bin/arm-none-eabi-gcc
DSXTOOL := $(TOOLS)/3dsxtool

INCLUDES := -Iinclude -I$(DEVKITPRO)/libctru/include

CFLAGS  := -Wall -O2 -g
CFLAGS  += -DARM11 -D_3DS
CFLAGS  += -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  += $(INCLUDES)

LDFLAGS := -specs=3dsx.specs -L$(DEVKITPRO)/libctru/lib
LDLIBS  := -lctru -lm

ELF := $(BUILD)/$(TARGET).elf
DSX := $(BUILD)/$(TARGET).3dsx

.PHONY: all clean
all: $(DSX)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: source/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJECTS) | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

$(DSX): $(ELF)
	$(DSXTOOL) $(ELF) $(DSX)

clean:
	rm -rf $(BUILD)