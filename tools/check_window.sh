#!/bin/sh
# Vigia -- checks the real window, on Wayland or on X11: Vigia opens a throw-away document on a
# private screen, the keyboard types a word into the visual editor, and autosave must write it to
# the file; then another program replaces the file and Vigia must not write over it.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   sh tools/check_window.sh wayland|x11 [program] [screen]   (default build/bin/vigia, :95)
#
# Wayland: a private Weston compositor nested in a private virtual X screen, so it has a keyboard.
# X11: a private virtual X screen (Xvfb). Both need xdotool.
set -u

MODE="$1"
VIGIA="${2:-build/bin/vigia}"
SCREEN="${3:-:95}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"
SOCK="wayland-vigia"
DATA="$(mktemp -d)"
DOC="$DATA/note.md"
printf '# Note\n\nFirst line.\n' > "$DOC"
VPID=0 WPID=0 XPID=0

# only the processes this check started ("kill 0" would stop the check itself)
finish() {
	for p in $VPID $WPID; do [ "$p" -gt 0 ] && kill "$p" 2>/dev/null; done
	sleep 1                             # Weston removes its socket before its screen goes
	[ "$XPID" -gt 0 ] && kill "$XPID" 2>/dev/null
	rm -rf "$DATA"
	exit "$1"
}

Xvfb "$SCREEN" -screen 0 1400x1000x24 >/dev/null 2>&1 & XPID=$!
sleep 1
if [ "$MODE" = wayland ]; then
	# a socket left by a Weston that was stopped would look like a running one
	pgrep -f -- "--socket=$SOCK" >/dev/null || rm -f "$XDG_RUNTIME_DIR/$SOCK" "$XDG_RUNTIME_DIR/$SOCK.lock"
	DISPLAY=$SCREEN weston --backend=x11 --socket=$SOCK --width=1300 --height=950 >/dev/null 2>&1 & WPID=$!
	n=0; while [ ! -S "$XDG_RUNTIME_DIR/$SOCK" ] && [ $n -lt 40 ]; do sleep 0.25; n=$((n + 1)); done
	[ -S "$XDG_RUNTIME_DIR/$SOCK" ] || { echo "FAIL  Weston did not start"; finish 1; }
	WAYLAND_DISPLAY=$SOCK GDK_BACKEND=wayland DISPLAY='' "$VIGIA" --data "$DATA" "$DOC" >/dev/null 2>&1 & VPID=$!
	CLASS=weston                        # the keyboard goes to Weston's window, and from there to Vigia
else
	DISPLAY=$SCREEN GDK_BACKEND=x11 "$VIGIA" --data "$DATA" "$DOC" >/dev/null 2>&1 & VPID=$!
	CLASS=vigia                         # the window class holds the program name
fi
sleep 8
WIN=$(DISPLAY=$SCREEN xdotool search --class $CLASS 2>/dev/null | tail -1)
[ -n "$WIN" ] || { echo "FAIL  $MODE: no window"; finish 1; }
# a click at the end of the text of the editor page, then a word
DISPLAY=$SCREEN xdotool windowfocus --sync "$WIN" mousemove --window "$WIN" 700 330 click 1 >/dev/null 2>&1
sleep 1
DISPLAY=$SCREEN xdotool key ctrl+End type --delay 60 ' zqxword'
n=0; while [ $n -lt 20 ] && ! grep -q zqxword "$DOC"; do sleep 0.5; n=$((n + 1)); done
if ! grep -q zqxword "$DOC"; then echo "FAIL  $MODE: the typed word was not saved"; finish 1; fi
echo "ok    $MODE: typed in the window and saved by itself"
grep -q '^# Note' "$DOC" && echo "ok    $MODE: the rest of the file kept as it was" || { echo "FAIL  $MODE: the file lost its heading"; finish 1; }
# another program replaces the file: Vigia shows it and does not write over it
printf '# Replaced\n\nBy another program.\n' > "$DOC.tmp" && mv "$DOC.tmp" "$DOC"
sleep 4
if grep -q 'By another program' "$DOC" && ! grep -q zqxword "$DOC"; then
	echo "ok    $MODE: a change made by another program is not overwritten"
else
	echo "FAIL  $MODE: the other program's change was overwritten"; finish 1
fi
finish 0
