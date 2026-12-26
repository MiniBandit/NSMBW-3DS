#=============================================================
#  NSMBW-3DS — 3DS homebrew build (libctru / devkitPro)
#
#    make         -> build/nsmbw3ds.elf + build/nsmbw3ds.3dsx
#    make clean   -> remove build/
#
#  Needs devkitPro at /opt/devkitpro (devkitARM + libctru).
#  Self-contained: libctru ships no Makefile template, so the
#  rules live here.
#=============================================================

export DEVKITPRO ?= /opt/devkitpro
DEVKITARM := $(DEVKITPRO)/devkitARM
TOOLS     := $(DEVKITPRO)/tools/bin
PY        ?= python3
TEX3DS    := $(TOOLS)/tex3ds

TARGET := nsmbw3ds
BUILD  := build
GEN    := $(BUILD)/gen

SOURCES := source/main.c source/player.c source/playeranim.c source/enemies.c source/critters.c source/beasts.c source/ice.c source/carry.c source/yoshi.c source/audio.c source/items.c source/spr.c source/level.c source/falsewall.c source/objects.c source/gimmick.c source/lifts.c source/rail.c source/backdrop.c source/u8arc.c source/gxtex.c source/layout.c source/lytcore.c source/save.c source/config.c source/unpack.c source/homeart.c source/menus.c source/screens.c source/hud.c source/msgtext.c source/wm3d.c source/wmgraph.c source/uicore.c source/ui2.c source/lower.c source/excfg.c source/extras.c source/bosses.c source/bowser.c source/airship.c source/brres.c source/r3d.c source/stereo.c source/screen.c source/act3d.c source/heap.c source/vault.c source/lockscreen.c source/movie.c source/filmcue.c source/filmfx.c source/bits.c source/house.c source/housedraw.c source/staff.c source/rooftop.c source/demo.c
OBJECTS := $(patsubst source/%.c,$(BUILD)/%.o,$(SOURCES))

CC      := $(DEVKITARM)/bin/arm-none-eabi-gcc
DSXTOOL := $(TOOLS)/3dsxtool

INCLUDES := -Iinclude -I$(GEN) -I$(DEVKITPRO)/libctru/include

CFLAGS  := -Wall -O2 -g
CFLAGS  += -D__3DS__
# make DEMO=1: plays a script and saves screenshots (source/demo.h)
ifdef DEMO
CFLAGS  += -DDEMO
endif
CFLAGS  += -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS  += $(INCLUDES)

LDFLAGS := -specs=3dsx.specs -Wl,--wrap=__system_allocateHeaps -L$(DEVKITPRO)/libctru/lib
# demo builds can make memory run out (source/demo.h, fail)
ifdef DEMO
LDFLAGS += -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=linearAlloc
endif
LDLIBS  := -lcitro2d -lcitro3d -lctru -lm

ELF := $(BUILD)/$(TARGET).elf
DSX := $(BUILD)/$(TARGET).3dsx

.PHONY: all clean sd cia update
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
$(MUSSTAMP): tools/mkmusic.py tools/brstm.py tools/brsar.py | $(BUILD)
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

# in the app's files, never in the program: quick updates carry only the program
SPRITES := $(BUILD)/romfs/spr.t3x
$(SPRITES): $(GEN)/spr.t3x
	mkdir -p $(dir $@)
	cp $< $@

$(BUILD)/spr.o $(BUILD)/enemies.o $(BUILD)/items.o: $(GEN)/spr.t3x source/spr.h

# main.c includes the generated headers, so generate them first.
$(OBJECTS): $(wildcard source/*.h)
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

$(GEN)/skin.shbin: source/skin.v.pica | $(BUILD)
	@mkdir -p $(GEN)
	$(TOOLS)/picasso -o $@ $<

$(GEN)/skin_shbin.h: $(GEN)/skin.shbin tools/shbin2h.py
	$(PY) tools/shbin2h.py $< $@ skin_shbin

$(BUILD)/r3d.o: $(GEN)/r3d_shbin.h $(GEN)/skin_shbin.h source/r3d.h source/brres.h source/gxtex.h source/u8arc.h source/layout.h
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
$(GEN)/lv.stamp: tools/mklevels.py tools/arealight.py tools/course.py tools/rails.py tools/render_bg.py tools/brres.py tools/render.py | $(BUILD)
	$(PY) tools/mklevels.py --outdir $(ROMFS)/lv --pngdir $(GEN)/lv
	touch $@

$(LVSTAMP): $(GEN)/lv.stamp tools/mksheets.py
	$(PY) tools/mksheets.py $(TEX3DS) $(GEN)/lv $(ROMFS)/lv
	touch $@

$(BUILD)/level.o: source/level.h
$(BUILD)/objects.o: source/objects.h source/level.h source/spr.h $(GEN)/spr.t3x

# The game's own sound effects, listed in source/audio.h (tools/mksfx.py).
SFXSTAMP := $(BUILD)/sfx.stamp
$(SFXSTAMP): tools/mksfx.py tools/rseq.py tools/brsar.py tools/brstm.py source/audio.h | $(BUILD)
	$(PY) tools/mksfx.py --outdir $(ROMFS)/sfx
	$(PY) tools/mksfx.py --film $(ROMFS)/film
	touch $@

# The smoke and fireworks of the story scenes, and the credits.
FXSTAMP := $(BUILD)/fx.stamp
$(FXSTAMP): tools/mkfx.py tools/mkstaff.py tools/brres.py | $(BUILD)
	mkdir -p $(ROMFS)/film
	$(PY) tools/mkfx.py extracted/files/Effect $(ROMFS)/film/demo.fx $(GEN)/demo_fx.png
	$(TEX3DS) -f rgba8 -z auto -o $(ROMFS)/film/demo_fx.t3x $(GEN)/demo_fx.png
	$(PY) tools/mkfx.py extracted/files/Effect $(ROMFS)/film/course.fx $(GEN)/course_fx.png course
	$(TEX3DS) -f etc1a4 -q high -z auto -o $(ROMFS)/film/course_fx.t3x $(GEN)/course_fx.png
	$(PY) tools/mkstaff.py extracted/files/US/EngUS/staffroll/staffroll.bin extracted/files/Object $(ROMFS)/film/staff.bin $(GEN)/staff.png
	$(TEX3DS) -f rgba5551 -z auto -o $(ROMFS)/film/staff.t3x $(GEN)/staff.png
	touch $@

SMDH := $(BUILD)/$(TARGET).smdh
# The name on the HOME Menu, short and long, and who made it
NAMES := "New Super Mario Bros. Wii" "New Super Mario Bros. Wii" "MiniBandit"
# Icon and banner from the disc's own channel banner.
ART := $(BUILD)/art/icon.png
$(ART): tools/discart.py extracted/files/opening.bnr | $(BUILD)
	$(PY) tools/discart.py extracted/files/opening.bnr $(BUILD)/art

$(SMDH): $(ART) Makefile | $(BUILD)
	$(TOOLS)/smdhtool --create $(NAMES) $(ART) $@

$(DSX): $(ELF) $(SMDH) $(SPRITES) $(LVSTAMP) $(MUSSTAMP) $(SFXSTAMP) $(FXSTAMP)
	$(DSXTOOL) $(ELF) $(DSX) --smdh=$(SMDH) --romfs=$(ROMFS)

# Put the game files the program reads at runtime, and the .3dsx, on an SD card
# (default: Azahar's). Without them the 3D models, backgrounds and menus are missing.
#   make sd            or    make sd SD=/Volumes/3DS
SD ?= $(HOME)/Library/Application Support/Azahar/sdmc
sd: $(DSX)
	$(PY) tools/sdcard.py --sd "$(SD)" --app $(DSX)

clean:
	rm -rf $(BUILD)

# Installable build: make cia. Needs makerom and bannertool (docs/BUILDING.md), on
# the PATH or in tools/bin/ (gitignored).
MAKEROM    ?= $(firstword $(wildcard tools/bin/makerom tools/bin/makerom.exe) makerom)
BANNERTOOL ?= $(firstword $(wildcard tools/bin/bannertool tools/bin/bannertool.exe) bannertool)
CIA := $(BUILD)/$(TARGET).cia
cia: $(CIA)
$(CIA): $(DSX) VERSION tools/titlever.py cia/nsmbw3ds.rsf tools/ciafiles.py tools/sdcard.py tools/vault.py $(wildcard build/consoles.txt)
	$(PY) tools/ciafiles.py $(ROMFS) extracted/files build/cia_romfs
	$(BANNERTOOL) makebanner -i $(BUILD)/art/banner.png -a $(BUILD)/art/banner.wav -o $(GEN)/banner.bnr
	$(MAKEROM) -f cia -target t -exefslogo -elf $(ELF) -rsf cia/nsmbw3ds.rsf \
		$(shell $(PY) tools/titlever.py full) \
		-icon $(SMDH) -banner $(GEN)/banner.bnr -DAPP_ROMFS="build/cia_romfs" -o $@
	$(PY) tools/titlever.py full $@

# Quick update: the same title with only the program in it, no game files and none of
# the game's art. It runs from the copy a full build made on the SD card. This is the
# only build that may be given to anyone else (docs/BUILDING.md).
VERSION := $(shell cat VERSION)
UPDATE  := $(BUILD)/NSMBW-3DS-Update.cia
update: $(UPDATE)
$(UPDATE): $(ELF) VERSION tools/titlever.py tools/plainart.py tools/openbanner.py tools/checkupdate.py cia/nsmbw3ds.rsf Makefile
	rm -rf $(BUILD)/update && mkdir -p $(BUILD)/update/romfs $(BUILD)/update/again
	$(PY) tools/plainart.py $(BUILD)/update
# which build this is, not only its number: two with the same number both put the icon in
	$(PY) -c "import hashlib; print('$(VERSION)', hashlib.sha256(open('$(ELF)', 'rb').read()).hexdigest()[:8])" > $(BUILD)/update/again/update.txt
	cp $(BUILD)/update/again/update.txt $(BUILD)/update/romfs/
	$(TOOLS)/smdhtool --create $(NAMES) $(BUILD)/update/icon.png $(BUILD)/update/icon.smdh
	$(TOOLS)/smdhtool --create "New Super Mario Bros. Wii" "$$(printf 'New Super Mario Bros. Wii\nOpen once to get the real icon')" "MiniBandit" $(BUILD)/update/icon.png $(BUILD)/update/first.smdh
	$(BANNERTOOL) makebanner -i $(BUILD)/update/banner.png -a $(BUILD)/update/banner.wav -o $(BUILD)/update/banner.bnr
	$(PY) tools/openbanner.py $(BUILD)/update/banner.bnr $(BUILD)/update/open.bnr
# the same program again, for the player's own logo to be drawn into (source/homeart.h). It
# counts as a full build: a newer number, so the HOME Menu reads its pictures
	$(MAKEROM) -f cia -target t -exefslogo -elf $(ELF) -rsf cia/nsmbw3ds.rsf \
		$(shell $(PY) tools/titlever.py full) \
		-icon $(BUILD)/update/icon.smdh -banner $(BUILD)/update/open.bnr -DAPP_ROMFS="$(BUILD)/update/again" -o $(BUILD)/update/romfs/again.cia
	$(PY) tools/titlever.py full $(BUILD)/update/romfs/again.cia
	$(PY) tools/checkupdate.py $(BUILD)/update/romfs/again.cia $(ELF) $(GEN)/spr.t3x
# only this one may install: am:net
	awk '{print} /^    - APT:U/{print "    - am:net"}' cia/nsmbw3ds.rsf > $(BUILD)/update/install.rsf
	grep -q "am:net" $(BUILD)/update/install.rsf
	$(MAKEROM) -f cia -target t -exefslogo -elf $(ELF) -rsf $(BUILD)/update/install.rsf \
		$(shell $(PY) tools/titlever.py update) \
		-icon $(BUILD)/update/first.smdh -banner $(BUILD)/update/banner.bnr -DAPP_ROMFS="$(BUILD)/update/romfs" -o $@
	$(PY) tools/titlever.py update $@
	$(PY) tools/checkupdate.py $@ $(ELF) $(GEN)/spr.t3x
