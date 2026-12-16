#!/bin/sh
# Vigia -- builds the Debian package: out/vigia_<version>_<arch>.deb
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
# Run by "make deb" after the program and the icons are built. The library dependencies are
# worked out by dpkg-shlibdeps from what the program and its update helper really link against;
# the rest (pkexec, which runs that helper as root, the SVG loader for the icon, the spelling
# dictionaries) is added by hand.
set -eu

VERSION="$1"
ARCH="$(dpkg --print-architecture)"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$ROOT/build/deb"
PKG="$STAGE/vigia"
OUT="$ROOT/out"

# the guides of another version are not packed (make guides writes them)
for l in en es ja; do
	pdftotext "$ROOT/docs/vigia_guide_$l.pdf" - | grep -qF "$VERSION" \
		|| { echo "make_deb.sh: docs/vigia_guide_$l.pdf is not of version $VERSION: run make guides" >&2; exit 1; }
done

rm -rf "$STAGE"
mkdir -p "$PKG/DEBIAN" "$OUT"
make -C "$ROOT" install DESTDIR="$PKG" PREFIX=/usr >/dev/null

# stripped, as Debian expects; the man page compressed
strip --strip-unneeded --remove-section=.comment --remove-section=.note "$PKG/usr/bin/vigia" \
	"$PKG/usr/libexec/vigia/install-update"
gzip -9n "$PKG/usr/share/man/man1/vigia.1"

# copyright and changelog, in the places and forms Debian expects
DOC="$PKG/usr/share/doc/vigia"
mkdir -p "$DOC"
cat > "$DOC/copyright" <<EOF
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: Vigia
Source: https://github.com/Gabriel-Castiglia/vigia-linux

Files: *
Copyright: 2026 Gabriel Castiglia
License: GPL-2.0-only
 This program is free software; you can redistribute it and/or modify it under the terms of
 the GNU General Public License, version 2, as published by the Free Software Foundation.
 .
 On Debian systems, the full text of the license is in /usr/share/common-licenses/GPL-2.

Files: usr/share/vigia/web/lib/*
Copyright: NHN Cloud Corp. (TOAST UI Editor); Marijn Haverbeke and others (ProseMirror);
 MarkedJS and Christopher Jeffrey (marked); Sindre Sorhus (github-markdown-css); Knut Sveidqvist
 and others (Mermaid); Khan Academy and others (KaTeX); Titus Wormer (gemoji); Ivan Sagalaev and
 others (highlight.js); Kevin Decker (jsdiff); Cure53 and others (DOMPurify)
License: MIT and BSD-3-Clause and MPL-2.0 and ISC and Apache-2.0
 The editor page bundles these libraries and the packages they use, unmodified except for the
 bundling. Each one keeps its own license; every license text, as published with its package,
 is in /usr/share/doc/vigia/THIRD-PARTY-LICENSES.txt. DOMPurify is used under the MPL-2.0 option
 of its MPL-2.0 / Apache-2.0 dual license; on Debian systems the MPL-2.0 is in
 /usr/share/common-licenses/MPL-2.0 and the Apache-2.0 in /usr/share/common-licenses/Apache-2.0.
EOF
DATE="$(date -R -d "$(sed -n 's/^#define VIGIA_DATE_STR *"\(.*\)"/\1/p' "$ROOT/src/version.h") 12:00")"
printf 'vigia (%s) stable; urgency=medium\n\n  * Vigia %s for Linux. Changes:\n    https://github.com/Gabriel-Castiglia/vigia-linux/blob/main/CHANGELOG.md\n\n -- Gabriel Castiglia <gabriel.castiglia@icloud.com>  %s\n' \
	"$VERSION" "$VERSION" "$DATE" | gzip -9n > "$DOC/changelog.gz"

# the dependencies: the libraries of the program and its helper, then the programs and data they use
mkdir -p "$STAGE/debian"
printf 'Source: vigia\n\nPackage: vigia\nArchitecture: any\n' > "$STAGE/debian/control"
DEPENDS="$(cd "$STAGE" && dpkg-shlibdeps -O -e"$PKG/usr/bin/vigia" -e"$PKG/usr/libexec/vigia/install-update" 2>/dev/null \
	| sed -n 's/^shlibs:Depends=//p')"
DEPENDS="$DEPENDS, librsvg2-common, pkexec"

SIZE="$(du -sk --exclude=DEBIAN "$PKG" | cut -f1)"
cat > "$PKG/DEBIAN/control" <<EOF
Package: vigia
Version: $VERSION
Architecture: $ARCH
Maintainer: Gabriel Castiglia <gabriel.castiglia@icloud.com>
Installed-Size: $SIZE
Depends: $DEPENDS
Recommends: hunspell-en-us | hunspell-dictionary
Suggests: hunspell-es
Section: editors
Priority: optional
Homepage: https://github.com/Gabriel-Castiglia/vigia-linux
Description: write Markdown visually and see it as GitHub shows it
 Vigia is a Markdown editor with three views: a visual editor with
 formatting buttons that writes the Markdown tags for you, the source with a
 live preview, and a read-only view rendered as GitHub renders it, with
 alerts, Mermaid diagrams, math, footnotes and emoji. When another program
 changes the open file, Vigia shows the new text at once. Tabs, a Files
 panel with favourites, an outline, search in the folders, spell check in
 several languages at once, autosave, crash recovery, export to
 self-contained HTML and updates checked by signature. English, Spanish and
 Japanese; GTK 4 and WebKitGTK, on Wayland and X11.
EOF

find "$PKG" -type d -exec chmod 755 {} +
find "$PKG/usr/share" -type f -exec chmod 644 {} +
DEB="$OUT/vigia_${VERSION}_${ARCH}.deb"
dpkg-deb --root-owner-group --build "$PKG" "$DEB" >/dev/null
echo "$DEB"
