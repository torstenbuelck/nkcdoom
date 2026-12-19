# Doom8088ST für den NKC (Tang Nano 20K)
#
#   make            DOOM.68K bauen: NKC-Schicht (nkc/) mit eigener Grafik (nkc/i_nkcv.c,
#                   16 Farben direkt in den Videoram) -> build/nkc/doom.68k
#   make VIEW=120   andere Sichtbreite (30, 60, 120; Standard 60 wie DOOMSTCM)
#                   -> build/nkc-v120/doom.68k (make karte legt es als DOOM120.68K ab)
#   make CPU=68020  für 68020-Bitstreams (-m68020 -msoft-float, Andi Forum #9)
#                   -> build/nkc-68020/doom.68k; läuft nicht auf dem 68000
#   make SEGC=1     R_RenderSegLoop in C wie im Original statt nkc/nkc_segloop.S
#                   -> build/nkc…-segc/doom.68k (Vergleich, FRAME_CRC)
#   make EXTRA=-DCONVERT_CHECK   zusätzliche Schalter (nach Änderung: touch der Datei)
#   make PERF3D=1   Messbau: 3D-Zeichnen aufgeteilt (BSP, Wände, Spalten, Sprites …),
#                   Aufstellung beim Ende -> build/nkc…-p3d/doom.68k (auch mit CPU/VIEW)
#   make dummy      Bauprobe mit i_dummy.c/i_dummyv.c (läuft nicht)
#   make sd         SD-Image für die Tang-Emulation: DOOM.68K und DOOMST16.WAD auf Laufwerk F:
#   make karte KARTE=/media/…   DOOM.68K, DOOM20.68K (68020), DOOM120.68K (Sicht 120), D20V120.68K (beides), JOIN.68K, CRC.68K, VTEST.68K
#                   und das WAD in Teilen (DOOMST16.W00 …)
#                   auf die FAT16-Austauschkarte (Ordner DOOM); am NKC mit MCOPY auf ein
#                   JADOS-Laufwerk. Doom liest die Teile wie eine Datei (nkc/jfile.c), oder
#                   JOIN setzt sie zusammen (JOIN Y:DOOMST16.WAD X:DOOMST16.W*).
#   make EXTRA=-DST_COUNT   zählt Neuzeichnen der Statusleiste und Patches (HUD), Zeile in der Aufstellung
#   make PROFILE=1  Messbau: Profiler durch Stichproben im Ton-Interrupt (nkc/nkc_prof.c),
#                   Funktionen mit ms je Bild beim Ende -> build/nkc…-prof/doom.68k
#   make messkarte KARTE=/media/…   Messbauten für den 68020 dazulegen:
#                   D20PROF.68K / D20PR120.68K (Profiler, Sicht 60/120),
#                   D20P3D.68K / D20P3V12.68K (PERF3D, Sicht 60/120)
#   make join       build/tools/join.68k (tools/join.c)
#   make rtest      build/tools/rtest.68k: JADOS-Lesen und Register prüfen (tools/rtest.c)
#   make ttest      build/tools/ttest.68k: Timer (mit/ohne Interrupt) und GDP-Status prüfen
#   make vtest      build/tools/vtest.68k: Videoram, Seitenwechsel, CLUT schrittweise prüfen
#   make bench      build/tools/bench.68k: ns je Speicherzugriff (RAM/Videoram) und Befehl
#   make crc        build/tools/crc.68k: CRC-32 von Dateien am NKC (tools/crc.c); die
#                   Sollwerte zeigt make karte (tools/crcsoll.py)
#   make wad        build/wad/DOOMST16.WAD: DS*-Lumps aus DOOM1.WAD (digitale Effekte, mksfx.py);
#                   make sd/karte nehmen es, sobald wad/DOOM1.WAD da ist
#   make clean
#
# Pfade lassen sich überschreiben, z. B.  make TOOLCHAIN=/opt/m68k-gcc

TOOLCHAIN ?= $(HOME)/Developer/toolchains/m68k-gcc
NKC_COMMON = $(TOOLCHAIN)/nkc_common/
PREFIX    ?= $(TOOLCHAIN)/bin/m68k-linux-
JADOSIMG  ?= $(HOME)/Developer/NKC/jadosimg/jadosimg.py

# SD-Karte der Tang-Emulation (68k-NKCEmu, Zweig tang-nano-emulation)
SD_SRC    ?= $(HOME)/Developer/toolchains/68k-NKCEmu-tang/resources/disks/sdcard_66MB.img
SD_IMG    ?= $(HOME)/Developer/toolchains/68k-NKCEmu-extra/doom/disks/doom_sd.img
SD_DRIVE  ?= F
WAD_ST    ?= wad/DOOMST16.WAD
DOOM1     ?= wad/DOOM1.WAD
# Mit DOOM1.WAD (Shareware v1.9): NKC-Fassung mit sauberen digitalen Effekten
# (tools/mksfx.py, build/wad/DOOMST16.WAD), sonst das WAD aus dem Doom8088ST-Release
WAD       ?= $(if $(wildcard $(DOOM1)),build/wad/DOOMST16.WAD,$(WAD_ST))
# Teile des WADs: MCOPY stürzt bei Dateien über den freien Speicher ab (1,9 MB)
WAD_PART  ?= 512k
WAD_PARTS  = build/wadparts
TOOLS_BUILD = build/tools

CC      = $(PREFIX)gcc
OBJCOPY = $(PREFIX)objcopy
OBJDUMP = $(PREFIX)objdump
SIZE    = $(PREFIX)size

D8      = Doom8088ST
VIEW   ?= 60

# Plattformdateien der anderen Rechner
PLATFORM = i_ast.c i_astv16.c i_astv2.c i_mac.c i_macv.c i_ql.c i_qlv2.c i_qlv8.c \
           i_3b1.c i_3b1v.c i_ibm.c i_vcgabw.c i_dummy.c i_dummyv.c
CORE    = $(filter-out $(addprefix $(D8)/,$(PLATFORM)),$(wildcard $(D8)/*.c))

# machine/endian.h liefert BYTE_ORDER/BIG_ENDIAN (r_draw.c braucht beides)
# -MMD -MP: gcc schreibt je Objekt die benutzten Header nach .d (eingebunden am Ende).
# Ohne das blieb build/nkc/jfile.o nach Änderungen an nkc/jados.h alt (04.12.2026).
# CPU nur für Doom selbst (die Werkzeuge und crt0 bleiben 68000, die Bibliotheken der
# Toolchain gibt es nur für 68000 – laufen auf dem 68020 unverändert)
CPU      ?= 68000
CPUFLAGS  = -m$(CPU)$(if $(filter 68000,$(CPU)),, -msoft-float)
BASEFLAGS = -O2 $(CPUFLAGS) -fomit-frame-pointer -std=gnu99 -include machine/endian.h -MMD -MP
LDBASE    = -m68000 -nostartfiles -T $(NKC_COMMON)rm_ram1.ld
# crt0 unbedingt ohne Rahmenzeiger: JADOS adressiert seine Variablen über A6, ein
# "link a6" in _start bringt die JADOS-Aufrufe durcheinander (Absturz vor main)
CRT0FLAGS = -O2 -m68000 -fomit-frame-pointer -std=gnu99 -Dndrcomp -DUSE_JADOS -I$(NKC_COMMON)

.PHONY: all nkc dummy sd karte join rtest ttest vtest bench crc clean

all: nkc

# --- NKC ----------------------------------------------------------------------------
# Bauoptionen wie der Atari-ST-16-Farben-Build (bast16.sh)
# eigener Ordner je CPU und Sichtbreite (die Schalter stecken in den Objekten)
NKC_BUILD  = build/nkc$(if $(filter 68000,$(CPU)),,-$(CPU))$(if $(filter 60,$(VIEW)),,-v$(VIEW))$(if $(PERF3D),-p3d)$(if $(PROFILE),-prof)$(if $(SEGC),-segc)
NKC_RENDER = -DFLAT_SPAN -DFLAT_NUKAGE1_COLOR=160 -DFLAT_SKY_COLOR=7 \
             -DWAD_FILE=\"DOOMST16.WAD\" -DVIEWWINDOWWIDTH=$(VIEW) -DNR_OF_COLORS=16
NKC_CFLAGS = $(BASEFLAGS) $(NKC_RENDER) -DNKC -I$(D8) -Inkc -I$(NKC_COMMON) \
             -include nkc/nkc_log.h $(if $(PERF3D),-DPERF3D) $(if $(PROFILE),-DPROFILE -fno-inline-functions-called-once) \
             $(if $(SEGC),,-DNKC_SEGASM) $(EXTRA)
NKC_SRCS   = nkc/i_nkc.c nkc/jfile.c nkc/nkc_log.c nkc/nkc_exc.c nkc/nkc_video.c nkc/nkc_timer.c nkc/nkc_mouse.c nkc/nkc_joy.c nkc/nkc_kbd.c nkc/nkc_perf.c nkc/nkc_texcache.c nkc/i_nkcv.c \
             $(if $(PROFILE),nkc/nkc_prof.c)
# Assembler (gcc mit Präprozessor, __mc68020__ je nach CPU)
NKC_ASRCS  = $(if $(SEGC),,nkc/nkc_segloop.S nkc/nkc_sprite.S)
NKC_OBJS   = $(patsubst $(D8)/%.c,$(NKC_BUILD)/%.o,$(CORE)) \
             $(patsubst nkc/%.c,$(NKC_BUILD)/%.o,$(NKC_SRCS)) \
             $(patsubst nkc/%.S,$(NKC_BUILD)/%.o,$(NKC_ASRCS))

nkc: $(NKC_BUILD)/doom.68k

$(NKC_BUILD)/doom.68k: $(NKC_BUILD)/doom.elf
	$(OBJCOPY) -O binary $< $@
	$(SIZE) $<

ifeq ($(PROFILE),)
$(NKC_BUILD)/doom.elf: $(NKC_OBJS) $(NKC_BUILD)/obj/crt0.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) -Wl,-Map,$(NKC_BUILD)/doom.map $(NKC_OBJS) -o $@
else
# Profiler: zweimal linken – erst mit leerer Symboltabelle, dann mit der aus dem ersten
# Durchgang (tools/profsyms.py legt sie nach .data, die Codeadressen bleiben gleich)
$(NKC_BUILD)/doom.elf: $(NKC_OBJS) $(NKC_BUILD)/obj/crt0.o tools/profsyms.py
	tools/profsyms.py - > $(NKC_BUILD)/profsyms0.c
	$(CC) $(NKC_CFLAGS) -c $(NKC_BUILD)/profsyms0.c -o $(NKC_BUILD)/profsyms0.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) $(NKC_OBJS) $(NKC_BUILD)/profsyms0.o -o $(NKC_BUILD)/doom1.elf
	$(PREFIX)nm -n --defined-only $(NKC_BUILD)/doom1.elf > $(NKC_BUILD)/doom1.nm
	tools/profsyms.py $(NKC_BUILD)/doom1.nm > $(NKC_BUILD)/profsyms.c
	$(CC) $(NKC_CFLAGS) -c $(NKC_BUILD)/profsyms.c -o $(NKC_BUILD)/profsyms.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) -Wl,-Map,$(NKC_BUILD)/doom.map $(NKC_OBJS) $(NKC_BUILD)/profsyms.o -o $@
	$(PREFIX)nm -n --defined-only $@ > $(NKC_BUILD)/doom.nm
	grep ' [TtWw] ' $(NKC_BUILD)/doom1.nm > $(NKC_BUILD)/code1.nm
	grep ' [TtWw] ' $(NKC_BUILD)/doom.nm > $(NKC_BUILD)/code.nm
	@cmp -s $(NKC_BUILD)/code1.nm $(NKC_BUILD)/code.nm \
		|| { echo "Profiler: Codeadressen haben sich beim zweiten Linken verschoben"; rm -f $@; exit 1; }
endif

# Änderungen am Doom-Kern als Patch (patches/DATEI.patch): die Datei wird nach
# build/nkc/src kopiert, gepatcht und von dort übersetzt; Doom8088ST bleibt unverändert.
NKC_PATCHED = g_game.c d_main.c i_audio.c r_draw.c

$(NKC_BUILD)/src/%.c: $(D8)/%.c patches/%.c.patch | $(NKC_BUILD)
	mkdir -p $(NKC_BUILD)/src
	cp $< $@
	patch -s --no-backup-if-mismatch $@ < patches/$*.c.patch

$(addprefix $(NKC_BUILD)/,$(NKC_PATCHED:.c=.o)): $(NKC_BUILD)/%.o: $(NKC_BUILD)/src/%.c nkc/nkc_log.h
	$(CC) $(NKC_CFLAGS) -c $< -o $@

# w_wad.c liest das WAD über JADOS (nkc/wadio.h lenkt fopen/fseek/fread um)
$(NKC_BUILD)/w_wad.o: $(D8)/w_wad.c nkc/wadio.h | $(NKC_BUILD)
	$(CC) $(NKC_CFLAGS) -include nkc/wadio.h -c $< -o $@

$(NKC_BUILD)/%.o: $(D8)/%.c nkc/nkc_log.h | $(NKC_BUILD)
	$(CC) $(NKC_CFLAGS) -c $< -o $@

$(NKC_BUILD)/%.o: nkc/%.c nkc/nkc_log.h | $(NKC_BUILD)
	$(CC) $(NKC_CFLAGS) -Wall -Wextra -c $< -o $@

$(NKC_BUILD)/%.o: nkc/%.S | $(NKC_BUILD)
	$(CC) $(CPUFLAGS) -MMD -MP -Inkc -DVIEWWINDOWWIDTH=$(VIEW) -c $< -o $@

$(NKC_BUILD)/obj/crt0.o: $(NKC_COMMON)crt0.c | $(NKC_BUILD)
	mkdir -p $(NKC_BUILD)/obj
	$(CC) $(CRT0FLAGS) -c $< -o $@

$(NKC_BUILD):
	mkdir -p $@

# --- SD-Image für die Tang-Emulation ---------------------------------------------------
# Kopie der mitgelieferten Karte; DOOM.68K und das WAD auf Laufwerk $(SD_DRIVE).
# Die Emulation vorher beenden, sie hält das Image offen.
# Wie auf der echten Hardware das WAD in Teilen (prüft das Lesen über Teilgrenzen).
sd: $(NKC_BUILD)/doom.68k $(TOOLS_BUILD)/join.68k $(TOOLS_BUILD)/crc.68k wadparts
	test -f $(SD_IMG) || cp --sparse=always $(SD_SRC) $(SD_IMG)
	python3 $(JADOSIMG) $(SD_IMG):$(SD_DRIVE) put $(NKC_BUILD)/doom.68k DOOM.68K
	python3 $(JADOSIMG) $(SD_IMG):$(SD_DRIVE) put $(TOOLS_BUILD)/join.68k JOIN.68K
	python3 $(JADOSIMG) $(SD_IMG):$(SD_DRIVE) put $(TOOLS_BUILD)/crc.68k CRC.68K
	-python3 $(JADOSIMG) $(SD_IMG):$(SD_DRIVE) rm DOOMST16.WAD 2>/dev/null
	for f in $(WAD_PARTS)/DOOMST16.W*; do \
		python3 $(JADOSIMG) $(SD_IMG):$(SD_DRIVE) put $$f $$(basename $$f) || exit 1; done
	python3 $(JADOSIMG) $(SD_IMG):$(SD_DRIVE) ls

# NKC-Fassung des WADs: DS*-Lumps aus DOOM1.WAD, 11905 Hz, vorn "NK" (tools/mksfx.py)
.PHONY: wad
wad: build/wad/DOOMST16.WAD

build/wad/DOOMST16.WAD: $(WAD_ST) $(DOOM1) tools/mksfx.py
	mkdir -p build/wad
	python3 tools/mksfx.py $(WAD_ST) $(DOOM1) $@

# WAD in Teile zu $(WAD_PART) (Vielfache von 1024 Byte): DOOMST16.W00, .W01 …
.PHONY: wadparts
wadparts: $(filter build/%,$(WAD))
	@test -f $(WAD) || { echo "$(WAD) fehlt (aus dem Doom8088ST-Release v20260429)"; exit 1; }
	rm -rf $(WAD_PARTS)
	mkdir -p $(WAD_PARTS)
	split -b $(WAD_PART) -d -a 2 $(WAD) $(WAD_PARTS)/DOOMST16.W
	ls -l $(WAD_PARTS)

# --- JOIN.68K: Dateien unter JADOS hintereinanderhängen ---------------------------------
join: $(TOOLS_BUILD)/join.68k

$(TOOLS_BUILD)/join.68k: $(TOOLS_BUILD)/join.elf
	$(OBJCOPY) -O binary $< $@

$(TOOLS_BUILD)/join.elf: tools/join.c nkc/jados.h $(NKC_BUILD)/obj/crt0.o
	mkdir -p $(TOOLS_BUILD)
	$(CC) -O2 -m68000 -fomit-frame-pointer -std=gnu99 -Wall -Wextra -Inkc -I$(NKC_COMMON) \
		-c tools/join.c -o $(TOOLS_BUILD)/join.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) $(TOOLS_BUILD)/join.o -o $@


# TTEST.68K: Timer ohne/mit Interrupt (nkc_timer.c) und GDP-Status, Fehlersuche Bitstreams
ttest: $(TOOLS_BUILD)/ttest.68k

$(TOOLS_BUILD)/ttest.68k: $(TOOLS_BUILD)/ttest.elf
	$(OBJCOPY) -O binary $< $@

$(TOOLS_BUILD)/ttest.elf: tools/ttest.c $(NKC_BUILD)/nkc_timer.o $(NKC_BUILD)/nkc_exc.o \
                          $(NKC_BUILD)/nkc_log.o $(NKC_BUILD)/obj/crt0.o
	mkdir -p $(TOOLS_BUILD)
	$(CC) -O2 -m68000 -fomit-frame-pointer -std=gnu99 -Wall -Wextra -Inkc -I$(NKC_COMMON) \
		-c tools/ttest.c -o $(TOOLS_BUILD)/ttest.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) $(TOOLS_BUILD)/ttest.o $(NKC_BUILD)/nkc_timer.o \
		$(NKC_BUILD)/nkc_exc.o $(NKC_BUILD)/nkc_log.o -o $@

# VTEST.68K: Videoram, Seiten, CLUT einzeln (Fehlersuche Cache-Bitstream)
vtest: $(TOOLS_BUILD)/vtest.68k

$(TOOLS_BUILD)/vtest.68k: $(TOOLS_BUILD)/vtest.elf
	$(OBJCOPY) -O binary $< $@

$(TOOLS_BUILD)/vtest.elf: tools/vtest.c $(NKC_BUILD)/nkc_timer.o $(NKC_BUILD)/nkc_exc.o \
                          $(NKC_BUILD)/nkc_log.o $(NKC_BUILD)/obj/crt0.o
	mkdir -p $(TOOLS_BUILD)
	$(CC) -O2 -m68000 -fomit-frame-pointer -std=gnu99 -Wall -Wextra -Inkc -I$(NKC_COMMON) \
		-c tools/vtest.c -o $(TOOLS_BUILD)/vtest.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) $(TOOLS_BUILD)/vtest.o $(NKC_BUILD)/nkc_timer.o \
		$(NKC_BUILD)/nkc_exc.o $(NKC_BUILD)/nkc_log.o -o $@

# BENCH.68K: Kosten von Speicherzugriffen (RAM/Videoram) und Befehlen
bench: $(TOOLS_BUILD)/bench.68k

$(TOOLS_BUILD)/bench.68k: $(TOOLS_BUILD)/bench.elf
	$(OBJCOPY) -O binary $< $@

$(TOOLS_BUILD)/bench.elf: tools/bench.c $(NKC_BUILD)/nkc_timer.o $(NKC_BUILD)/nkc_exc.o \
                          $(NKC_BUILD)/nkc_log.o $(NKC_BUILD)/obj/crt0.o
	mkdir -p $(TOOLS_BUILD)
	$(CC) -O2 -m68000 -fomit-frame-pointer -std=gnu99 -Wall -Wextra -Inkc -I$(NKC_COMMON) \
		-c tools/bench.c -o $(TOOLS_BUILD)/bench.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) $(TOOLS_BUILD)/bench.o $(NKC_BUILD)/nkc_timer.o \
		$(NKC_BUILD)/nkc_exc.o $(NKC_BUILD)/nkc_log.o -o $@

# RTEST.68K: Fehlersuche SETREC/READREC, Registerprobe (-R), mit Timer/Ausnahmen von Doom
rtest: $(TOOLS_BUILD)/rtest.68k

$(TOOLS_BUILD)/rtest.68k: $(TOOLS_BUILD)/rtest.elf
	$(OBJCOPY) -O binary $< $@

$(TOOLS_BUILD)/rtest.elf: tools/rtest.c nkc/jados.h $(NKC_BUILD)/nkc_timer.o $(NKC_BUILD)/nkc_exc.o \
                          $(NKC_BUILD)/nkc_log.o $(NKC_BUILD)/obj/crt0.o
	mkdir -p $(TOOLS_BUILD)
	$(CC) -O2 -m68000 -fomit-frame-pointer -std=gnu99 -Wall -Wextra -Inkc -I$(NKC_COMMON) \
		-c tools/rtest.c -o $(TOOLS_BUILD)/rtest.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) $(TOOLS_BUILD)/rtest.o $(NKC_BUILD)/nkc_timer.o \
		$(NKC_BUILD)/nkc_exc.o $(NKC_BUILD)/nkc_log.o -o $@

# --- CRC.68K: Prüfsummen am NKC ---------------------------------------------------------
crc: $(TOOLS_BUILD)/crc.68k

$(TOOLS_BUILD)/crc.68k: $(TOOLS_BUILD)/crc.elf
	$(OBJCOPY) -O binary $< $@

$(TOOLS_BUILD)/crc.elf: tools/crc.c nkc/jados.h $(NKC_BUILD)/obj/crt0.o
	mkdir -p $(TOOLS_BUILD)
	$(CC) -O2 -m68000 -fomit-frame-pointer -std=gnu99 -Wall -Wextra -Inkc -I$(NKC_COMMON) \
		-c tools/crc.c -o $(TOOLS_BUILD)/crc.o
	$(CC) $(LDBASE) -L$(NKC_BUILD) $(TOOLS_BUILD)/crc.o -o $@

# --- Austauschkarte (FAT16) für echte Hardware ------------------------------------------
# 68020-Fassung über einen eigenen make-Lauf (eigene Objekte in build/nkc-68020)
.PHONY: nkc020 nkc120 nkc020v120
nkc020:
	$(MAKE) CPU=68020 nkc
nkc120:
	$(MAKE) VIEW=120 nkc
nkc020v120:
	$(MAKE) CPU=68020 VIEW=120 nkc

karte: $(NKC_BUILD)/doom.68k nkc020 nkc120 nkc020v120 $(TOOLS_BUILD)/join.68k $(TOOLS_BUILD)/crc.68k \
       $(TOOLS_BUILD)/vtest.68k $(TOOLS_BUILD)/bench.68k wadparts
	@test -n "$(KARTE)" && test -d "$(KARTE)" || { echo "KARTE=Einhängepunkt der FAT16-Karte angeben"; exit 1; }
	mkdir -p "$(KARTE)/DOOM"
	rm -f "$(KARTE)/DOOM/DOOMST16.WAD"
	cp $(NKC_BUILD)/doom.68k "$(KARTE)/DOOM/DOOM.68K"
	cp build/nkc-68020/doom.68k "$(KARTE)/DOOM/DOOM20.68K"
	cp build/nkc-v120/doom.68k "$(KARTE)/DOOM/DOOM120.68K"
	cp build/nkc-68020-v120/doom.68k "$(KARTE)/DOOM/D20V120.68K"
	cp $(TOOLS_BUILD)/vtest.68k "$(KARTE)/DOOM/VTEST.68K"
	cp $(TOOLS_BUILD)/bench.68k "$(KARTE)/DOOM/BENCH.68K"
	cp $(TOOLS_BUILD)/join.68k "$(KARTE)/DOOM/JOIN.68K"
	cp $(TOOLS_BUILD)/crc.68k "$(KARTE)/DOOM/CRC.68K"
	cp $(WAD_PARTS)/DOOMST16.W* "$(KARTE)/DOOM/"
	@# auf volle 1024-Byte-Sektoren auffüllen: Dann ist das Füllmuster des letzten Sektors
	@# festgelegt, und auch die erste Spalte von CRC.68K muss passen
	truncate -s %1024 "$(KARTE)"/DOOM/*.68K "$(KARTE)"/DOOM/DOOMST16.W*
	sync
	ls -l "$(KARTE)/DOOM"
	@echo "Sollwerte für CRC.68K (am NKC: CRC DOOM.68K DOOMST16.W*):"
	@tools/crcsoll.py "$(KARTE)"/DOOM/DOOM.68K "$(KARTE)"/DOOM/DOOM20.68K "$(KARTE)"/DOOM/DOOM120.68K "$(KARTE)"/DOOM/D20V120.68K "$(KARTE)"/DOOM/VTEST.68K "$(KARTE)"/DOOM/BENCH.68K "$(KARTE)"/DOOM/CRC.68K "$(KARTE)"/DOOM/JOIN.68K "$(KARTE)"/DOOM/DOOMST16.W*

.PHONY: messkarte
messkarte:
	@test -n "$(KARTE)" && test -d "$(KARTE)" || { echo "KARTE=Einhängepunkt der FAT16-Karte angeben"; exit 1; }
	$(MAKE) CPU=68020 PROFILE=1
	$(MAKE) CPU=68020 VIEW=120 PROFILE=1
	$(MAKE) CPU=68020 PERF3D=1
	$(MAKE) CPU=68020 VIEW=120 PERF3D=1
	mkdir -p "$(KARTE)/DOOM"
	cp build/nkc-68020-prof/doom.68k "$(KARTE)/DOOM/D20PROF.68K"
	cp build/nkc-68020-v120-prof/doom.68k "$(KARTE)/DOOM/D20PR120.68K"
	cp build/nkc-68020-p3d/doom.68k "$(KARTE)/DOOM/D20P3D.68K"
	cp build/nkc-68020-v120-p3d/doom.68k "$(KARTE)/DOOM/D20P3V12.68K"
	truncate -s %1024 "$(KARTE)"/DOOM/D20PR*.68K "$(KARTE)"/DOOM/D20P3*.68K
	sync
	@tools/crcsoll.py "$(KARTE)"/DOOM/D20PROF.68K "$(KARTE)"/DOOM/D20PR120.68K \
		"$(KARTE)"/DOOM/D20P3D.68K "$(KARTE)"/DOOM/D20P3V12.68K

# --- Bauprobe mit Dummy-Plattform ------------------------------------------------------
DUMMY_BUILD  = build/dummy-m68k
DUMMY_RENDER = -DFLAT_SPAN -DNR_OF_COLORS=16 -DVIEWWINDOWWIDTH=60 -DWAD_FILE=\"DOOMST16.WAD\"
DUMMY_OBJS   = $(patsubst $(D8)/%.c,$(DUMMY_BUILD)/%.o,$(CORE) $(D8)/i_dummy.c $(D8)/i_dummyv.c) \
               $(DUMMY_BUILD)/stubs.o

dummy: $(DUMMY_BUILD)/doom.68k

$(DUMMY_BUILD)/doom.68k: $(DUMMY_BUILD)/doom.elf
	$(OBJCOPY) -O binary $< $@
	$(SIZE) $<

$(DUMMY_BUILD)/doom.elf: $(DUMMY_OBJS) $(DUMMY_BUILD)/obj/crt0.o
	$(CC) $(LDBASE) -L$(DUMMY_BUILD) -Wl,-Map,$(DUMMY_BUILD)/doom.map $(DUMMY_OBJS) -o $@

$(DUMMY_BUILD)/%.o: $(D8)/%.c | $(DUMMY_BUILD)
	$(CC) $(BASEFLAGS) $(DUMMY_RENDER) -c $< -o $@

$(DUMMY_BUILD)/stubs.o: nkc/stubs.c | $(DUMMY_BUILD)
	$(CC) $(BASEFLAGS) -c $< -o $@

$(DUMMY_BUILD)/obj/crt0.o: $(NKC_COMMON)crt0.c | $(DUMMY_BUILD)
	mkdir -p $(DUMMY_BUILD)/obj
	$(CC) $(CRT0FLAGS) -c $< -o $@

$(DUMMY_BUILD):
	mkdir -p $@

clean:
	rm -rf build

-include $(NKC_OBJS:.o=.d) $(DUMMY_OBJS:.o=.d)
