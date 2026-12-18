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

SOURCES := source/main.c source/player.c source/enemies.c source/audio.c source/items.c source/spr.c source/level.c source/objects.c source/u8arc.c source/gxtex.c source/layout.c source/lytcore.c source/save.c source/menus.c source/hud.c source/msgtext.c source/wm3d.c source/wmgraph.c source/uicore.c source/ui2.c source/excfg.c source/extras.c source/brres.c source/r3d.c source/act3d.c
OBJECTS := $(patsubst source/%.c,$(BUILD)/%.o,$(SOURCES)) $(GEN)/sprites.o

CC      := $(DEVKITARM)/bin/arm-none-eabi-gcc
DSXTOOL := $(TOOLS)/3dsxtool

INCLUDES := -Iinclude -I$(GEN) -I$(DEVKITPRO)/libctru/include

CFLAGS  := -Wall -O2 -g
CFLAGS  += -D__3DS__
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

$(BUILD)/audio.o: source/audio.h

# Course music: every stream the courses use, as DSP-ADPCM (the 3DS DSP
# plays the Wii's codec natively) -> romfs/music/<zone music id>.mus
MUSSTAMP := $(BUILD)/music.stamp
$(MUSSTAMP): tools/mkmusic.py tools/brstm.py | $(BUILD)
	$(PY) tools/mkmusic.py --romfs $(ROMFS)/music
	touch $@

# Character sprites rendered from the game's own 3D models (gitignored).
# (needs numpy + Pillow: pip3 install numpy pillow)
$(GEN)/spr_sheet.png: tools/mksprites.py tools/brres.py tools/render.py | $(BUILD)
	$(PY) tools/mksprites.py --outdir $(GEN)

$(GEN)/spr_offs.h: $(GEN)/spr_sheet.png tools/mkoffs.py
	$(PY) tools/mkoffs.py $(GEN)/spr_sheet.png 64 16 $@

$(BUILD)/spr.o: $(GEN)/spr_offs.h

$(GEN)/spr.t3x: $(GEN)/spr_sheet.png
	$(TEX3DS) -o $(GEN)/spr.t3x $(GEN)/spr_sheet.png

$(GEN)/sprites.o: $(GEN)/spr.t3x | $(BUILD)
	$(CC) $(CFLAGS) -c $(GEN)/sprites.S -o $@

$(BUILD)/spr.o $(BUILD)/enemies.o $(BUILD)/items.o: $(GEN)/spr.t3x source/spr.h

# main.c includes the generated headers, so generate them first.
$(BUILD)/main.o: source/level.h source/objects.h $(GEN)/spr.t3x source/spr.h source/player.h source/enemies.h source/audio.h source/items.h
$(BUILD)/items.o: source/items.h source/player.h
$(BUILD)/player.o: source/player.h
$(BUILD)/enemies.o: source/enemies.h source/player.h

$(BUILD):
	mkdir -p $(BUILD)

# Model shader: picasso -> .shbin -> C array (embedded in r3d.c)
$(GEN)/r3d.shbin: source/r3d.v.pica | $(BUILD)
	mkdir -p $(GEN)
	$(TOOLS)/picasso -o $@ $<

$(GEN)/r3d_shbin.h: $(GEN)/r3d.shbin tools/shbin2h.py
	$(PY) tools/shbin2h.py $< $@ r3d_shbin

$(BUILD)/r3d.o: $(GEN)/r3d_shbin.h source/r3d.h source/brres.h source/gxtex.h source/u8arc.h source/layout.h
$(BUILD)/act3d.o: source/act3d.h source/r3d.h source/player.h
$(BUILD)/enemies.o: source/act3d.h
$(BUILD)/ui2.o: source/ui2.h source/uicore.h source/player.h
$(BUILD)/menus.o: source/ui2.h source/uicore.h
$(BUILD)/extras.o: source/extras.h source/excfg.h source/act3d.h
$(BUILD)/main.o: source/act3d.h source/r3d.h

# Several sources include spr.h, which includes the generated spr_meta.h.
$(BUILD)/%.o: source/%.c | $(BUILD) $(GEN)/spr_sheet.png
	$(CC) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJECTS) | $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

# Every course area on the disc -> romfs/lv (gitignored, derived from the
# game): .lvl packages from mklevels.py, tile sheets converted by tex3ds.
ROMFS   := $(BUILD)/romfs
LVSTAMP := $(BUILD)/levels.stamp

# (mklevels.py needs numpy + Pillow: pip3 install numpy pillow)
$(GEN)/lv.stamp: tools/mklevels.py tools/render_bg.py tools/brres.py tools/render.py | $(BUILD)
	$(PY) tools/mklevels.py --outdir $(ROMFS)/lv --pngdir $(GEN)/lv
	touch $@

$(LVSTAMP): $(GEN)/lv.stamp
	for p in $(GEN)/lv/*.png; do \
		t=$(ROMFS)/lv/$$(basename $$p .png).t3x; \
		if [ ! -f $$t ] || [ $$p -nt $$t ]; then \
			$(TEX3DS) -f rgba8 -z auto -o $$t $$p || exit 1; \
		fi; \
	done
	touch $@

$(BUILD)/level.o: source/level.h
$(BUILD)/objects.o: source/objects.h source/level.h source/spr.h $(GEN)/spr.t3x

# Sound effects with a real sample on their first note (tools/mksfx.py).
SFXSTAMP := $(BUILD)/sfx.stamp
$(SFXSTAMP): tools/mksfx.py tools/brsar.py tools/brstm.py | $(BUILD)
	$(PY) tools/mksfx.py --outdir $(ROMFS)/sfx
	touch $@

SMDH := $(BUILD)/$(TARGET).smdh
$(SMDH): assets/icon.png | $(BUILD)
	$(TOOLS)/smdhtool --create "NSMBW 3DS" "Homebrew port (own disc data)" "Jake" assets/icon.png $@

$(DSX): $(ELF) $(SMDH) $(LVSTAMP) $(MUSSTAMP) $(SFXSTAMP)
	$(DSXTOOL) $(ELF) $(DSX) --smdh=$(SMDH) --romfs=$(ROMFS)

clean:
	rm -rf $(BUILD)