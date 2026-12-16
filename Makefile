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
PY        ?= python3
TEX3DS    := $(TOOLS)/tex3ds

TARGET := nsmbw3ds
BUILD  := build
GEN    := $(BUILD)/gen

SOURCES := source/main.c source/player.c source/enemies.c source/audio.c source/items.c
OBJECTS := $(patsubst source/%.c,$(BUILD)/%.o,$(SOURCES)) $(GEN)/assets.o $(GEN)/coll.o $(GEN)/music.o

CC      := $(DEVKITARM)/bin/arm-none-eabi-gcc
DSXTOOL := $(TOOLS)/3dsxtool

INCLUDES := -Iinclude -I$(GEN) -I$(DEVKITPRO)/libctru/include

CFLAGS  := -Wall -O2 -g
CFLAGS  += -DARM11 -D_3DS
CFLAGS  += -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  += $(INCLUDES)

LDFLAGS := -specs=3dsx.specs -L$(DEVKITPRO)/libctru/lib
LDLIBS  := -lcitro2d -lcitro3d -lctru -lm

ELF := $(BUILD)/$(TARGET).elf
DSX := $(BUILD)/$(TARGET).3dsx

.PHONY: all clean
all: $(DSX)

# Generated background assets (gitignored): pack the used tiles of course
# 01-01 layer 1 into a power-of-two sheet, convert with tex3ds, and embed.
# tex3ds takes the image file directly (a .t3s manifest is not an input here).
$(GEN)/bg.t3x: tools/mk3dtex.py $(wildcard tools/*.py) | $(BUILD)
	$(PY) tools/mk3dtex.py --course 01-01 --layer 1 --outdir $(GEN)
	$(TEX3DS) -o $(GEN)/bg.t3x $(GEN)/bg_sheet.png

$(GEN)/assets.o: $(GEN)/bg.t3x | $(BUILD)
	$(CC) $(CFLAGS) -c $(GEN)/assets.S -o $@

# Collision map for the player (gitignored, derived from the game).
$(GEN)/coll.S: tools/mkcoll.py $(wildcard tools/*.py) | $(BUILD)
	$(PY) tools/mkcoll.py --course 01-01 --layer 1 --outdir $(GEN)

$(GEN)/coll.o: $(GEN)/coll.S | $(BUILD)
	$(CC) $(CFLAGS) -c $(GEN)/coll.S -o $@

# Course music: the BRSTM's DSP-ADPCM, played natively by the 3DS DSP.
$(GEN)/music.S: tools/mkmusic.py tools/brstm.py | $(BUILD)
	$(PY) tools/mkmusic.py --stream STRM_BGM_CHIJOU --outdir $(GEN)

$(GEN)/music.o: $(GEN)/music.S | $(BUILD)
	$(CC) $(CFLAGS) -c $(GEN)/music.S -o $@

$(BUILD)/audio.o: $(GEN)/music.S source/audio.h

# main.c includes the generated headers, so generate them first.
$(BUILD)/main.o: $(GEN)/bg.t3x $(GEN)/coll.S source/player.h source/enemies.h source/audio.h source/items.h
$(BUILD)/items.o: source/items.h source/player.h
$(BUILD)/player.o: source/player.h
$(BUILD)/enemies.o: source/enemies.h source/player.h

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