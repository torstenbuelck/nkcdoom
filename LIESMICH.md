# Doom für den NKC – Tang Nano 20K, 68020

Stand 23.12.2026. (English version: `README.md`.)

Doom (Shareware, Episode 1) auf dem NKC-SoC im Tang Nano 20K. Grundlage ist **Doom8088ST**
von Frenkel Smeijers (Atari-ST-Fassung von Doom8088, GPL v2). Darauf sitzt eine eigene
NKC-Schicht: Grafik direkt in den GDP-Videoram, digitaler Ton über den AY-3-8910,
PS/2-Tastatur im Rohmodus, PS/2-Maus, Joystick an der IOE, FPGA-Timer, WAD-Lesen über
JADOS.


## Voraussetzung: der richtige Bitstream

Die Programme sind für den **68020** übersetzt und brauchen **7 MB RAM**. Sie laufen nur mit

    NKC_68020_CACHE_I2C_EDID_PS2_KEYB_PCB_7MB.fs

von Andi, aus seinem Repository https://github.com/avg67/nkc, Ordner `tang_nano_20k`, und zwar in
der Fassung **mit HDMI-Fix** (Commit `a6d4a33` vom 11.12.2026 oder neuer). Ältere Stände
dieses Bitstreams verlieren unter Doom das HDMI-Bild. Das passende GP mit 7 MB steckt im
Bitstream.

**Glatte Farben ab Commit `08ed29c` (22.12.2026):** Dieser Stand des Bitstreams kann 512×256 mit
256 Farben. Doom erkennt das selbst und zeigt dann statt des 16-Farben-Rasters (Schachbrett aus
zwei Farben) die Mischfarbe beider Farben – gleich schnell, ohne neues WAD. Mit älteren Ständen
bleibt das Raster wie bisher. `/NOMIX` schaltet die Mischfarben ab.

Mit anderen Bitstreams läuft es nicht: Auf einer 68000-CPU stürzen die Programme ab, ohne
7 MB fehlt der Speicher.

Laden ins SRAM (bis zum Ausschalten) bzw. ins Flash (dauerhaft), z. B. mit openFPGALoader:

    openFPGALoader -b tangnano20k    NKC_68020_CACHE_I2C_EDID_PS2_KEYB_PCB_7MB.fs
    openFPGALoader -b tangnano20k -f NKC_68020_CACHE_I2C_EDID_PS2_KEYB_PCB_7MB.fs

Außerdem: JADOS 3.50 (von SD), ein JADOS-Laufwerk mit gut 2,2 MB frei, PS/2-Tastatur,
PS/2-Maus (empfohlen), Ton über HDMI.


## Download

Fertige Programme samt WAD gibt es unter **Releases** dieses Repositories
(`doom-nkc-68020-….zip`):

| Datei | Inhalt |
|---|---|
| `DOOM.68K` | Doom, Sichtbreite 120 (feiner, empfohlen) |
| `DOOMFAST.68K` | Doom, Sichtbreite 60 (gröber, schneller) |
| `DOOMST16.W00` … `W03` | das WAD in vier Teilen (siehe unten) |
| `CRC.68K` | Prüfsummen am NKC nachrechnen |
| `mksfx.py` | Werkzeug, mit dem das WAD für den NKC entstanden ist |
| `quelltext/` | Quelltext dieses Stands (GPL) |


## Übertragen

Am einfachsten über die FAT-Austauschkarte: Dateien auf die Karte kopieren, am NKC
z. B. `MCD DOOM` und dann jede Datei einzeln mit `MCOPY DATEI X:` auf ein freies
JADOS-Laufwerk `X:` holen.

Das WAD liegt in **vier Teilen zu 512 KB** bei, weil MCOPY bei Dateien abstürzt, die größer
sind als der freie Speicher. Doom liest die Teile wie eine Datei: Fehlt `DOOMST16.WAD`,
öffnet es `DOOMST16.W00`, `W01` … von selbst. Zusammensetzen ist nicht nötig.

Prüfen am NKC (auf dem Ziellaufwerk):

    CRC DOOM.68K DOOMFAST.68K CRC.68K DOOMST16.W*

| Datei | CRC |
|---|---|
| DOOM.68K | 3df69f61 |
| DOOMFAST.68K | 1415ccd7 |
| CRC.68K | 1300fad3 |
| DOOMST16.W00 | 72a06df6 |
| DOOMST16.W01 | c463d094 |
| DOOMST16.W02 | 3b3560e2 |
| DOOMST16.W03 | c4561619 |

Nach einem Absturz den NKC einmal aus- und einschalten: Ein Reset allein ließ JADOS bei uns
gelegentlich in verdorbenem Zustand zurück.


## Starten

Auf dem Laufwerk mit den WAD-Teilen (aktuelles Laufwerk):

    DOOM

oder `DOOMFAST` für die schnellere, gröbere Fassung.

Mit F10 geht es zurück zu JADOS. Am Ende steht eine kleine Messung auf dem Schirm (Bilder je
Sekunde, Zeit je Bildphase); sie wird auch als `DOOMLOG.TXT` auf das aktuelle Laufwerk
geschrieben.

**Sichtbreite:** Doom8088 rechnet die 3D-Sicht schmaler und vergrößert sie. Bei `DOOM`
wird jeder Sichtpunkt 4 Bildpunkte breit, bei `DOOMFAST` 8. `DOOM` sieht deutlich besser aus
(ferne Gegner sind erkennbar) und spielt sich gut. `DOOMFAST` ist schneller, aber grob.


## Schalter

Schalter mit `/` oder `-`, Groß/Klein egal.

| Schalter | Wirkung |
|---|---|
| `/TIMEDEMO DEMO3` | Demo so schnell wie möglich abspielen und messen |
| `/MOUSESPEED n` | Drehgeschwindigkeit der Maus (Standard 128) |
| `/MOUSEY` | Maus vor/zurück = gehen |
| `/NOMOUSE` | Maus aus |
| `/J` | Joystick an der IOE, Port A (Bit 0 links, 1 rechts, 2 hoch, 3 runter, 4 Feuer) |
| `/JN` | Joystick, Belegung wie im NKC-Buch (Bit 0 rechts, 1 links, 2 hoch, 3 runter, 4 Feuer) |
| `/JA` | Joystick, Atari-Belegung (Bit 0 hoch, 1 runter, 2 links, 3 rechts, 4 Feuer) |
| `/PCFX` | Effekte im PC-Lautsprecher-Stil statt digital |
| `/NOSOUND` | ohne Ton |
| `/NORAW` | Tastatur im ASCII-Modus statt roh (dann keine zwei Tasten gleichzeitig) |
| `/KEYDELAY n` | nur ASCII-Modus: Haltezeit der ersten Taste in ms |
| `/NOMIX` | Raster statt Mischfarben (nur Bitstream ab `08ed29c`) |


## Steuerung

| Taste | Wirkung |
|---|---|
| Cursor hoch/runter | gehen |
| Cursor links/rechts | drehen |
| W / S | vor / zurück |
| A / D, `,` / `.` | seitwärts |
| Alt (AltGr) + links/rechts | seitwärts |
| Umschalt | rennen |
| Strg, Leertaste | feuern |
| E, Return | benutzen (Türen, Schalter), im Menü auswählen |
| Bild auf/ab, `[` / `]` | Waffe wechseln |
| Tab | Karte, dort `-` / `+` zoomen |
| ESC | Menü |
| F10 | Ende, zurück zu JADOS |
| Ziffernblock 8/2/4/6 | wie Cursor |

**Maus:** drehen, linke Taste feuern, rechte Taste vorwärts, mittlere Taste benutzen.

**Joystick** (mit `/J`, `/JN` oder `/JA`): hoch/runter gehen, links/rechts drehen, Knopf feuert;
Umschalt rennt. In Menüs wirkt er wie Cursor und Return (Ja/Nein-Abfragen brauchen die Tastatur).
Den Stick beim Start nicht bewegen: Doom erkennt aus der Ruhelage, ob gedrückt 0 oder 1 bedeutet.

Buchstaben gehen zusätzlich als Zeichen durch, die bekannten Cheats funktionieren also.


## Wie schnell?

Timedemo `DEMO3` mit Ton, am Tang Nano mit dem oben genannten Bitstream:

| Programm | Bilder/s |
|---|---|
| `DOOM` | 16,03 (Bitstream `a6d4a33`, Raster), 15,96 (`08ed29c`, Mischfarben) |
| `DOOMFAST` | 21,28 (Bitstream `a6d4a33`, Raster) |

Im Spiel ist es meist etwas schneller als in der Timedemo.


## Bekannte Eigenheiten

- Nur Episode 1 (Shareware). Böden und Decken sind einfarbig, 16 Farben mit Raster, wie bei
  Doom8088ST (mit Bitstream ab `08ed29c`: Mischfarben aus je zwei dieser 16 Farben).
- Der Bildschirmrand blitzt rot oder gelb, wenn man getroffen wird oder etwas aufsammelt.
  Doom8088ST färbt dafür Farbe 0 um, wie der Atari ST seinen Rand. Das ist so gewollt.
- Sehr langsame Mausbewegungen kommen nicht an: Der Bitstream zählt je PS/2-Meldung die
  Bewegung geteilt durch 4.


## Woher das WAD kommt

`DOOMST16.WAD` stammt aus dem Release **v20260429** von Doom8088ST
(https://github.com/FrenkelS/Doom8088ST/releases). Frenkel erzeugt es mit seinem Werkzeug
jWadUtil aus dem Shareware-WAD von Doom (Big-Endian, 16 Farben, vorberechnete Grafiken).

Die digitalen Soundeffekte darin (die 52 `DS*`-Lumps) klingen verzerrt: jWadUtil kappt beim
Umrechnen die negative Halbwelle. Für den NKC haben wir sie mit **`mksfx.py`** durch die
Originale aus dem Shareware-WAD `DOOM1.WAD` (Version 1.9, MD5
`f0cefca49926d00903cf57551d901abe`) ersetzt: vorzeichenlos 8 Bit, 11905 Hz (die Abtastrate
des NKC), vorn eine Kennung „NK“, an der Doom die NKC-Fassung erkennt. Alle anderen Lumps
sind bytegleich mit dem Release. Nachbauen:

    python3 tools/mksfx.py DOOMST16.WAD DOOM1.WAD DOOMNKC.WAD
    split -b 524288 -d -a 2 DOOMNKC.WAD DOOMST16.W

Ergebnis (`DOOMNKC.WAD`, 1 998 266 Byte): MD5 `b1022685683e74d362f3848717e9be04`.
Beim Kopieren auf die Karte wurde der letzte Teil auf volle 1024 Byte aufgefüllt (JADOS
arbeitet in Sektoren), daher weicht dessen Länge ab.


## Bauen

Man braucht Andis GCC-Toolchain für m68k-elf (gcc 6.3.0, binutils 2.34, newlib 3.3.0)
mit `nkc_common` und `libnkc.a`, siehe nkcforum.de, Forum „Crosscompiler“.

```
git clone --recursive https://github.com/torstenbuelck/nkcdoom.git
make CPU=68020 VIEW=120     # build/nkc-68020-v120/doom.68k  = DOOM.68K
make CPU=68020              # build/nkc-68020/doom.68k       = DOOMFAST.68K
make TOOLCHAIN=/pfad/zu/m68k-gcc
make wad                    # build/wad/DOOMST16.WAD (NKC-Fassung, mksfx.py)
make wadparts               # build/wadparts/DOOMST16.W00 …
make karte KARTE=/media/…   # alles auf die FAT-Austauschkarte (Ordner DOOM)
```

Im Quelltext und im Makefile heißen die beiden Fassungen nach CPU und Sichtbreite
(`D20V120` bzw. `DOOM20`); für das Release-Paket sind sie in `DOOM` und `DOOMFAST`
umbenannt. Ohne `CPU=68020` entstehen 68000-Fassungen (für die 68k-Bitstreams; langsamer).
Weitere Ziele (Messbauten, Testprogramme, Emulation) stehen oben im Makefile.

Das WAD gehört nicht ins Repository: `DOOMST16.WAD` aus dem Doom8088ST-Release nach
`wad/` legen, für die NKC-Fassung mit sauberem Ton zusätzlich `DOOM1.WAD` (Shareware 1.9).

Aufbau der Quellen:

| Pfad | Inhalt |
|---|---|
| `Doom8088ST/` | Doom8088ST von Frenkel Smeijers (Submodul, Stand `1b359d3`, unverändert) |
| `patches/` | die wenigen Änderungen am Doom-Kern, beim Bauen angewendet |
| `nkc/i_nkc.c` | Systemschicht: Speicher, Zeit, Tastatur, Ton, Ende |
| `nkc/i_nkcv.c` | Grafik: 3D-Sicht, Umsetzen in den Videoram, Statusleiste, Menüs |
| `nkc/nkc_*.c` | Videoram, Timer, Maus, Tastatur, Joystick, Texturspalten-Cache, Messung |
| `nkc/nkc_*.S` | Wandschleife (`R_RenderSegLoop`) und Sprites in Assembler |
| `nkc/jfile.c` | WAD lesen über JADOS (auch in Teilen) |
| `tools/` | mksfx.py, CRC/JOIN und Testprogramme für den NKC, Emulation |


## Lizenz

Doom8088ST und Doom8088 stehen unter der GNU GPL v2 (`LICENSE`), die NKC-Schicht ebenfalls
(GPL v2 oder neuer). Doom und die Shareware-Episode: © 1993 id Software.


## Dank

- Frenkel Smeijers für Doom8088 und Doom8088ST
- Andi (avg67) für den NKC im Tang Nano, die Bitstreams, den Emulator und schnelle Hilfe
- id Software für Doom

Portierung auf den NKC: Torsten Bülck, mit Claude (Anthropic).
