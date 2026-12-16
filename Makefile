# Vigia for Linux -- build, install and package.
# Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
# SPDX-License-Identifier: GPL-2.0-only
#
#   make                 build/bin/vigia (it runs from there, with the web/ and samples/ of the tree)
#                        and build/libexec/vigia/install-update, the helper that installs updates
#   make check           the self-test (on a virtual screen, with a test build of the helper,
#                        build/libexec/vigia/install-update-test) and the source audit
#   make install         into $(DESTDIR)$(PREFIX), /usr/local by default
#   make shots, guides   the screenshots and the user guides (docs/)
#   make deb             out/vigia_<version>_<arch>.deb (tools/make_deb.sh)

PREFIX  ?= /usr/local
DESTDIR ?=
CC      ?= gcc
APP_ID  := io.github.gabriel_castiglia.Vigia
VERSION := $(shell sed -n 's/^\#define VIGIA_VERSION_STR *"\(.*\)"/\1/p' src/version.h)
DATE    := $(shell sed -n 's/^\#define VIGIA_DATE_STR *"\(.*\)"/\1/p' src/version.h)

PKGS    := gtk4 webkitgtk-6.0 json-glib-1.0 libsoup-3.0 gnutls enchant-2
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -D_FORTIFY_SOURCE=2 -fstack-protector-strong \
           $(shell pkg-config --cflags $(PKGS))
LDFLAGS += -Wl,-z,relro,-z,now
LDLIBS  := $(shell pkg-config --libs $(PKGS))

SRC     := $(filter-out src/install_update.c,$(wildcard src/*.c))
OBJ     := $(SRC:src/%.c=build/obj/%.o)
ICONS   := 16 24 32 48 64 128 256 512
SHARE   := $(DESTDIR)$(PREFIX)/share/vigia
DOCDIR  := $(DESTDIR)$(PREFIX)/share/doc/vigia
HELPER  := build/libexec/vigia/install-update
XVFB    ?= xvfb-run -a -s "-screen 0 1400x1000x24"

all: build/bin/vigia $(HELPER)

# the icon, compiled into the program so it can be tinted in the chosen colour
src/icon_svg.h: assets/icon.svg tools/embed_svg.py
	python3 tools/embed_svg.py $< $@

build/obj/theme.o: src/icon_svg.h

build/obj/%.o: src/%.c src/vigia.h src/ui_strings.h src/version.h
	@mkdir -p build/obj
	$(CC) $(CFLAGS) -c $< -o $@

build/bin/vigia: $(OBJ)
	@mkdir -p build/bin
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# what pkexec runs as root to install an update: the signature code and nothing else of Vigia
$(HELPER): build/obj/install_update.o build/obj/signature.o
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $^ $(shell pkg-config --libs glib-2.0 gnutls)

# the self-test's build of it: run without root, with stand-ins in its working folder; never installed
build/obj/install_update_test.o: src/install_update.c src/vigia.h src/ui_strings.h src/version.h
	@mkdir -p build/obj
	$(CC) $(CFLAGS) -DINSTALL_UPDATE_TEST -c $< -o $@

$(HELPER)-test: build/obj/install_update_test.o build/obj/signature.o
	@mkdir -p $(dir $@)
	$(CC) $(LDFLAGS) -o $@ $^ $(shell pkg-config --libs glib-2.0 gnutls)

build/icons: assets/icon.svg
	for s in $(ICONS); do mkdir -p build/icons/$${s}x$${s}; \
		rsvg-convert -w $$s -h $$s $< -o build/icons/$${s}x$${s}/$(APP_ID).png; done
	touch $@

# the man page and the AppStream data take the version and date from src/version.h
build/%: data/%.in src/version.h
	@mkdir -p build
	sed -e 's/@VERSION@/$(VERSION)/g' -e 's/@DATE@/$(DATE)/g' $< > $@

check: all $(HELPER)-test
	$(XVFB) ./build/bin/vigia --selftest=build/selftest.log; rc=$$?; cat build/selftest.log; exit $$rc
	python3 tools/audit_sources.py

install: all build/icons build/vigia.1 build/$(APP_ID).metainfo.xml
	install -Dm755 build/bin/vigia $(DESTDIR)$(PREFIX)/bin/vigia
	install -Dm755 $(HELPER) $(DESTDIR)$(PREFIX)/libexec/vigia/install-update
	cd web && find . -type f ! -name THIRD-PARTY-LICENSES.txt -exec install -Dm644 {} $(SHARE)/web/{} \;
	for f in samples/*.md; do install -Dm644 $$f $(SHARE)/$$f; done
	install -Dm644 data/$(APP_ID).desktop $(DESTDIR)$(PREFIX)/share/applications/$(APP_ID).desktop
	install -Dm644 build/$(APP_ID).metainfo.xml $(DESTDIR)$(PREFIX)/share/metainfo/$(APP_ID).metainfo.xml
	install -Dm644 assets/icon.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/$(APP_ID).svg
	for s in $(ICONS); do install -Dm644 build/icons/$${s}x$${s}/$(APP_ID).png \
		$(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/$(APP_ID).png; done
	install -Dm644 build/vigia.1 $(DESTDIR)$(PREFIX)/share/man/man1/vigia.1
	install -Dm644 web/THIRD-PARTY-LICENSES.txt $(DOCDIR)/THIRD-PARTY-LICENSES.txt
	for f in docs/vigia_guide_en.pdf docs/vigia_guide_es.pdf docs/vigia_guide_ja.pdf; do \
		[ -f $$f ] && install -Dm644 $$f $(DOCDIR)/$$(basename $$f) || true; done
	# straight into the system (not a package being staged): the menu and the icon show at once
	if [ -z "$(DESTDIR)" ]; then gtk-update-icon-cache -q -t -f $(PREFIX)/share/icons/hicolor 2>/dev/null || true; \
		update-desktop-database -q $(PREFIX)/share/applications 2>/dev/null || true; fi

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/vigia $(DESTDIR)$(PREFIX)/share/applications/$(APP_ID).desktop \
	      $(DESTDIR)$(PREFIX)/share/metainfo/$(APP_ID).metainfo.xml $(DESTDIR)$(PREFIX)/share/man/man1/vigia.1 \
	      $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/$(APP_ID).svg
	for s in $(ICONS); do rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$${s}/apps/$(APP_ID).png; done
	rm -rf $(SHARE) $(DOCDIR) $(DESTDIR)$(PREFIX)/libexec/vigia

shots: all
	sh tools/make_shots.sh

guides: shots build/icons
	python3 tools/make_guide.py

deb: all build/icons build/vigia.1 build/$(APP_ID).metainfo.xml
	sh tools/make_deb.sh $(VERSION)

clean:
	rm -rf build out src/icon_svg.h

.PHONY: all check install uninstall shots guides deb clean
