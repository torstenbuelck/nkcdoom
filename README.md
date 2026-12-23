# Doom for the NKC – Tang Nano 20K, 68020

As of 2026-12-23. (Deutsche Fassung: `LIESMICH.md`.)

Doom (shareware, episode 1) on the NKC system-on-chip in the Tang Nano 20K. It is based on
**Doom8088ST** by Frenkel Smeijers (the Atari ST edition of Doom8088, GPL v2), with an NKC
layer on top: graphics drawn directly into the GDP video RAM, digital sound through the
AY-3-8910, PS/2 keyboard in raw mode, PS/2 mouse, joystick on the IOE, FPGA timer, WAD access
through JADOS.


## Requirement: the right bitstream

The programs are compiled for the **68020** and need **7 MB of RAM**. They only run with

    NKC_68020_CACHE_I2C_EDID_PS2_KEYB_PCB_7MB.fs

by Andi, from his repository https://github.com/avg67/nkc, folder `tang_nano_20k`, in the
version **with the HDMI fix** (commit `a6d4a33` of 2026-12-11 or later). Older builds of this
bitstream lose the HDMI picture while Doom is running. The matching 7 MB GP is part of the
bitstream.

**Smooth colours from commit `08ed29c` (2026-12-22):** this build of the bitstream offers 512×256
with 256 colours. Doom detects it by itself and then shows the blend of both colours instead of the
16-colour dithering (a checkerboard of two colours) – at the same speed, with no new WAD. With
older builds the dithering stays as before. `/NOMIX` turns the blended colours off.

Other bitstreams will not work: a 68000 CPU crashes on these programs, and without 7 MB
there is not enough memory.

Load it into SRAM (until power-off) or into flash (permanent), e.g. with openFPGALoader:

    openFPGALoader -b tangnano20k    NKC_68020_CACHE_I2C_EDID_PS2_KEYB_PCB_7MB.fs
    openFPGALoader -b tangnano20k -f NKC_68020_CACHE_I2C_EDID_PS2_KEYB_PCB_7MB.fs

You also need JADOS 3.50 (booted from SD), a JADOS drive with a good 2.2 MB free, a PS/2
keyboard, a PS/2 mouse (recommended) and sound via HDMI.


## Download

Ready-made programs including the WAD are under **Releases** of this repository
(`doom-nkc-68020-….zip`):

| File | Content |
|---|---|
| `DOOM.68K` | Doom, view width 120 (finer, recommended) |
| `DOOMFAST.68K` | Doom, view width 60 (coarser, faster) |
| `DOOMST16.W00` … `W03` | the WAD in four parts (see below) |
| `CRC.68K` | check the checksums on the NKC |
| `mksfx.py` | the tool used to make the WAD for the NKC |
| `quelltext/` | source code of this version (GPL) |


## Transfer

The easiest way is the FAT exchange card: copy the files to the card, then on the NKC e.g.
`MCD DOOM` and fetch each file with `MCOPY FILE X:` onto a free JADOS drive `X:`.

The WAD comes in **four parts of 512 KB** because MCOPY crashes on files larger than the
free memory. Doom reads the parts as one file: if `DOOMST16.WAD` is missing, it opens
`DOOMST16.W00`, `W01` … by itself. There is no need to join them.

Check on the NKC (on the target drive):

    CRC DOOM.68K DOOMFAST.68K CRC.68K DOOMST16.W*

| File | CRC |
|---|---|
| DOOM.68K | 3df69f61 |
| DOOMFAST.68K | 1415ccd7 |
| CRC.68K | 1300fad3 |
| DOOMST16.W00 | 72a06df6 |
| DOOMST16.W01 | c463d094 |
| DOOMST16.W02 | 3b3560e2 |
| DOOMST16.W03 | c4561619 |

After a crash, power the NKC off and on: a reset alone occasionally left JADOS in a corrupted
state for us.


## Starting

On the drive with the WAD parts (current drive):

    DOOM

or `DOOMFAST` for the faster, coarser version.

F10 returns to JADOS. At the end a short measurement is shown (frames per second, time per
frame phase); it is also written as `DOOMLOG.TXT` to the current drive.

**View width:** Doom8088 renders the 3D view narrower and scales it up. With `DOOM` every
view pixel is 4 screen pixels wide, with `DOOMFAST` 8. `DOOM` looks much better (distant
enemies are recognisable) and plays well. `DOOMFAST` is faster but coarse.


## Switches

Switches start with `/` or `-`, case does not matter.

| Switch | Effect |
|---|---|
| `/TIMEDEMO DEMO3` | play the demo as fast as possible and measure |
| `/MOUSESPEED n` | mouse turning speed (default 128) |
| `/MOUSEY` | mouse forward/back = walk |
| `/NOMOUSE` | mouse off |
| `/J` | joystick on the IOE, port A (bit 0 left, 1 right, 2 up, 3 down, 4 fire) |
| `/JN` | joystick, layout as in the NKC book (bit 0 right, 1 left, 2 up, 3 down, 4 fire) |
| `/JA` | joystick, Atari layout (bit 0 up, 1 down, 2 left, 3 right, 4 fire) |
| `/PCFX` | PC-speaker style effects instead of digital sound |
| `/NOSOUND` | no sound |
| `/NORAW` | keyboard in ASCII mode instead of raw (then no two keys at once) |
| `/NOMIX` | dithering instead of blended colours (bitstream `08ed29c` or later only) |
| `/KEYDELAY n` | ASCII mode only: hold time of the first key in ms |


## Controls

| Key | Action |
|---|---|
| Cursor up/down | walk |
| Cursor left/right | turn |
| W / S | forward / back |
| A / D, `,` / `.` | strafe |
| Alt (AltGr) + left/right | strafe |
| Shift | run |
| Ctrl, Space | fire |
| E, Return | use (doors, switches), select in menus |
| Page up/down, `[` / `]` | change weapon |
| Tab | map, `-` / `+` to zoom |
| ESC | menu |
| F10 | quit to JADOS |
| Keypad 8/2/4/6 | like the cursor keys |

The keyboard layout is German (Y and Z as printed on a German keyboard).

**Mouse:** turn, left button fire, right button forward, middle button use.

**Joystick** (with `/J`, `/JN` or `/JA`): up/down walk, left/right turn, button fires; Shift runs.
In menus it acts as cursor keys and Return (yes/no questions need the keyboard). Do not move the
stick while Doom starts: it learns from the rest position whether pressed means 0 or 1.

Letters are also passed on as characters, so the well-known cheats work.


## How fast?

Timedemo `DEMO3` with sound, on the Tang Nano with the bitstream named above:

| Program | frames/s |
|---|---|
| `DOOM` | 16.03 (bitstream `a6d4a33`, dithered), 15.96 (`08ed29c`, blended) |
| `DOOMFAST` | 21.28 (bitstream `a6d4a33`, dithered) |

In actual play it is usually a little faster than in the timedemo.


## Known quirks

- Episode 1 only (shareware). Floors and ceilings are flat-coloured, 16 colours with
  dithering, as in Doom8088ST (with bitstream `08ed29c` or later: blends of two of these
  16 colours).
- The screen border flashes red or yellow when you are hit or pick something up. Doom8088ST
  recolours colour 0 for this, the way the Atari ST colours its border. This is intended.
- Very slow mouse movements do not register: the bitstream counts the movement divided
  by 4 per PS/2 report.


## Where the WAD comes from

`DOOMST16.WAD` comes from release **v20260429** of Doom8088ST
(https://github.com/FrenkelS/Doom8088ST/releases). Frenkel creates it with his tool jWadUtil
from the Doom shareware WAD (big-endian, 16 colours, preprocessed graphics).

The digital sound effects in it (the 52 `DS*` lumps) sound distorted: jWadUtil clips the
negative half-wave when converting. For the NKC we replaced them with **`mksfx.py`** by the
originals from the shareware WAD `DOOM1.WAD` (version 1.9, MD5
`f0cefca49926d00903cf57551d901abe`): unsigned 8 bit, 11905 Hz (the NKC's sample rate), with
an "NK" tag in front by which Doom recognises the NKC version. All other lumps are
byte-identical to the release. To rebuild:

    python3 tools/mksfx.py DOOMST16.WAD DOOM1.WAD DOOMNKC.WAD
    split -b 524288 -d -a 2 DOOMNKC.WAD DOOMST16.W

Result (`DOOMNKC.WAD`, 1,998,266 bytes): MD5 `b1022685683e74d362f3848717e9be04`.
The last part was padded to a full 1024 bytes when it was copied to the card (JADOS works in
sectors), so its length differs.


## Building

You need Andi's GCC toolchain for m68k-elf (gcc 6.3.0, binutils 2.34, newlib 3.3.0) with
`nkc_common` and `libnkc.a`, see nkcforum.de, forum "Crosscompiler".

```
git clone --recursive https://github.com/torstenbuelck/nkcdoom.git
make CPU=68020 VIEW=120     # build/nkc-68020-v120/doom.68k  = DOOM.68K
make CPU=68020              # build/nkc-68020/doom.68k       = DOOMFAST.68K
make TOOLCHAIN=/path/to/m68k-gcc
make wad                    # build/wad/DOOMST16.WAD (NKC version, mksfx.py)
make wadparts               # build/wadparts/DOOMST16.W00 …
make karte KARTE=/media/…   # everything onto the FAT exchange card (folder DOOM)
```

In the source and the Makefile the two versions are named after CPU and view width
(`D20V120` and `DOOM20`); for the release package they are renamed to `DOOM` and
`DOOMFAST`. Without `CPU=68020` you get 68000 versions (for the 68k bitstreams; slower).
Further targets (measurement builds, test programs, emulation) are listed at the top of the
Makefile. Comments and notes in the source are in German.

The WAD is not part of the repository: put `DOOMST16.WAD` from the Doom8088ST release into
`wad/`, and for the NKC version with clean sound also `DOOM1.WAD` (shareware 1.9).

Source layout:

| Path | Content |
|---|---|
| `Doom8088ST/` | Doom8088ST by Frenkel Smeijers (submodule, revision `1b359d3`, unmodified) |
| `patches/` | the few changes to the Doom core, applied while building |
| `nkc/i_nkc.c` | system layer: memory, time, keyboard, sound, exit |
| `nkc/i_nkcv.c` | graphics: 3D view, conversion into video RAM, status bar, menus |
| `nkc/nkc_*.c` | video RAM, timer, mouse, keyboard, joystick, texture column cache, measurement |
| `nkc/nkc_*.S` | wall loop (`R_RenderSegLoop`) and sprites in assembly |
| `nkc/jfile.c` | reading the WAD through JADOS (also in parts) |
| `tools/` | mksfx.py, CRC/JOIN and test programs for the NKC, emulation |


## Licence

Doom8088ST and Doom8088 are licensed under the GNU GPL v2 (`LICENSE`), and so is the NKC
layer (GPL v2 or later). Doom and the shareware episode: © 1993 id Software.


## Thanks

- Frenkel Smeijers for Doom8088 and Doom8088ST
- Andi (avg67) for the NKC on the Tang Nano, the bitstreams, the emulator and quick help
- id Software for Doom

NKC port: Torsten Bülck, with Claude (Anthropic).
