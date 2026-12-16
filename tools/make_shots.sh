#!/bin/sh
# Vigia -- the screenshots of the READMEs and the guides, taken on a virtual screen (Xvfb), so no
# window opens on the desktop. Each one is drawn by Vigia itself (--shot) with the default settings
# and the sample document in the language of the picture: nothing of the computer it runs on.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   sh tools/make_shots.sh        (XVFB="xvfb-run -n 94" picks the virtual screen)
set -e
cd "$(dirname "$0")/.."
mkdir -p docs/images
XVFB="${XVFB:-xvfb-run -a}"
# at scale 2, so the pictures stay sharp in the guides
# (a fixed screen number can still be held a moment by the previous picture's server: tried again)
# Vigia ends with 1 when the page did not load or came out blank, and then writes no picture.
LOG="$(mktemp)"
trap 'rm -f "$LOG"' EXIT
run() {
  for try in 1 2 3; do
    GDK_SCALE=2 $XVFB -s "-screen 0 3200x2400x24" ./build/bin/vigia "$@" >"$LOG" 2>&1 && return 0
    sleep 2
  done
  cat "$LOG" >&2
  echo "make_shots.sh: no picture for $*" >&2
  return 1
}
for l in en es ja; do
  run --shot=docs/images/main_$l.png --lang=$l --theme=light --view=visual --size=1480x820
  run --shot=docs/images/source_$l.png --lang=$l --theme=light --view=source --size=1480x820
  run --shot=docs/images/preview_dark_$l.png --lang=$l --theme=dark --accent=purple --view=preview --size=1480x820
  run --shot=docs/images/theme_$l.png --lang=$l --theme=light --window=theme
  run --shot=docs/images/layout_$l.png --lang=$l --theme=light --window=layout
  run --shot=docs/images/spell_$l.png --lang=$l --theme=light --window=spell
  run --shot=docs/images/about_$l.png --lang=$l --theme=light --window=about
done
