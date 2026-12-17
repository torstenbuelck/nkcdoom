#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Torsten Bülck und Claude
#
# emu.sh – Doom in der Tang-Nano-Emulation (68k-NKCEmu, Zweig tang-nano-emulation) testen.
#
#   tools/emu.sh run [SEK] [ARGS]  SD-Image befüllen (make sd), Emulation starten, von SD
#                                  booten, auf F: "DOOM ARGS" starten, warten bis DOOMLOG.TXT
#                                  erscheint (höchstens SEK Sekunden, Standard 180),
#                                  Bildschirmfoto, Emulation beenden, DOOMLOG.TXT zeigen.
#                                  ARGS Standard: -timedemo demo3. Mit SHOTS=1 alle ~3 s
#                                  ein Bild nach build/emu/frame-NN.png
#   tools/emu.sh start | stop      Emulation starten/beenden
#   tools/emu.sh boot              starten, von SD booten, auf F: wechseln
#   tools/emu.sh cmd 'TEXT'        Befehlszeile eintippen + Return
#   tools/emu.sh keys TEXT         Text eintippen (Belegung der Emulation, siehe unten)
#   tools/emu.sh shot DATEI.png    Bildschirmfoto des GDP-Fensters
#   tools/emu.sh log               DOOMLOG.TXT von F: anzeigen (Emulation vorher beenden)
#
# Eingaben gehen über xdotool (XWayland); wtype kommt in der Tang-Emulation nicht an.
# Die Emulation wertet Scancodes mit deutscher Belegung aus (der Host ist US): '-' liegt
# auf der Taste '/', ':' auf Umschalt+'.', y und z sind vertauscht.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
RUN=${NKCEMU_RUN:-$HOME/Developer/toolchains/68k-NKCEmu-extra/doom}
EMU=${NKCEMU_BIN:-$HOME/Developer/toolchains/68k-NKCEmu-tang/build/68k-nkcemu}
GEOM=${NKCEMU_GEOM:-200,100 512x512}
JADOSIMG=${JADOSIMG:-$HOME/Developer/NKC/jadosimg/jadosimg.py}
SD_IMG=$RUN/disks/doom_sd.img
OUT=$ROOT/build/emu
export DISPLAY=${DISPLAY:-:0}

wait_s() { timeout "$1" tail -f /dev/null || true; }

win() {
	xdotool search --name "GDP64 graphics output" 2>/dev/null | head -1
}

focus() {
	local w
	for _ in $(seq 20); do
		w=$(win)
		[ -n "$w" ] && { xdotool windowactivate --sync "$w" 2>/dev/null || true; return 0; }
		wait_s 0.5
	done
	echo "Fenster der Emulation nicht gefunden" >&2
	return 1
}

# Text tippen: '-' -> slash, ':' -> shift+period, '*' -> shift+bracketright, y <-> z
keys() {
	local s=$1 c i
	for ((i = 0; i < ${#s}; i++)); do
		c=${s:i:1}
		case "$c" in
		-) xdotool key slash ;;
		/) xdotool key shift+7 ;;
		:) xdotool key shift+period ;;
		' ') xdotool key space ;;
		.) xdotool key period ;;
		,) xdotool key comma ;;
		\*) xdotool key shift+bracketright ;;
		y) xdotool key z ;;
		z) xdotool key y ;;
		*) xdotool key "$c" ;;
		esac
		wait_s 0.05
	done
}

start() {
	pgrep -x 68k-nkcemu >/dev/null && { echo "Emulation läuft bereits" >&2; exit 1; }
	cd "$RUN"
	cp "${NKCEMU_CONF:-config.yaml.orig}" config.yaml
	setsid nohup timeout 3600 "$EMU" > emu.log 2>&1 < /dev/null &
	cd - >/dev/null
}

# Emulation starten, im GP-Menü von der SD-Karte booten (N, 7), auf F: wechseln
boot() {
	start
	wait_s 8                          # GP-Menü (Autoboot von Diskette scheitert vorher)
	focus
	xdotool key n; wait_s 2           # GP: Booten
	xdotool key 7; wait_s 8           # SD-Card -> JADOS, AUTOEXEC.BAT
	keys 'F:'; xdotool key Return; wait_s 1
}

stop() {
	pkill -x 68k-nkcemu || true
	for _ in $(seq 20); do pgrep -x 68k-nkcemu >/dev/null || break; wait_s 0.25; done
}

case "${1:-}" in
run)
	secs=${2:-180}
	args=${3:--timedemo demo3}
	stop
	make -C "$ROOT" sd >/dev/null
	python3 "$JADOSIMG" "$SD_IMG:F" rm DOOMLOG.TXT >/dev/null 2>&1 || true
	mkdir -p "$OUT"
	boot
	keys "doom $args"; xdotool key Return
	echo "läuft: DOOM $args (höchstens $secs s)"
	# warten, bis Doom DOOMLOG.TXT geschrieben hat (Lesen des Images stört die Emulation nicht)
	t0=$SECONDS
	n=0
	rm -f "$OUT"/frame-*.png
	until python3 "$JADOSIMG" "$SD_IMG:F" ls 2>/dev/null | grep -q '^DOOMLOG '; do
		[ $((SECONDS - t0)) -ge "$secs" ] && { echo "Zeit abgelaufen"; break; }
		if [ -n "${SHOTS:-}" ]; then
			n=$((n + 1))
			grim -g "$GEOM" "$(printf '%s/frame-%02d.png' "$OUT" "$n")"
		fi
		wait_s 3
	done
	wait_s 1
	grim -g "$GEOM" "$OUT/screen.png"
	stop
	echo "Bildschirm: $OUT/screen.png"
	if python3 "$JADOSIMG" "$SD_IMG:F" get DOOMLOG.TXT "$OUT/doomlog.txt" 2>/dev/null; then
		tr -d '\0' < "$OUT/doomlog.txt" | tr -d '\r'
	else
		echo "(kein DOOMLOG.TXT)"
	fi
	;;
start) start ;;
boot) stop; boot ;;
cmd) focus; keys "$2"; xdotool key Return ;;
stop) stop ;;
keys) focus; keys "$2" ;;
shot) grim -g "$GEOM" "$2" ;;
log) python3 "$JADOSIMG" "$SD_IMG:F" get DOOMLOG.TXT /dev/stdout | tr -d '\0' | tr -d '\r' ;;
*) sed -n '4,20p' "$0"; exit 1 ;;
esac
