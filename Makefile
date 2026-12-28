VERSION = 1.0.0
PREFIX = /usr/local
BINDIR = $(PREFIX)/bin
MANDIR = $(PREFIX)/share/man
SVDIR = /etc/sv
PKG_CONFIG = pkg-config

CFLAGS ?= -O2
ALL_CFLAGS = -std=c11 -D_GNU_SOURCE -DVERSION='"$(VERSION)"' -Wall -Wextra \
	$(shell $(PKG_CONFIG) --cflags libpulse) $(CPPFLAGS) $(CFLAGS)
LIBS = $(shell $(PKG_CONFIG) --libs libpulse)

OBJ = src/main.o src/daemon.o src/watch.o src/codec.o

all: hp-mute-leds

hp-mute-leds: $(OBJ)
	$(CC) $(ALL_CFLAGS) $(LDFLAGS) -o $@ $(OBJ) $(LIBS)

$(OBJ): src/codec.h src/daemon.h src/watch.h Makefile

.c.o:
	$(CC) $(ALL_CFLAGS) -c -o $@ $<

install: all
	install -Dm755 hp-mute-leds $(DESTDIR)$(BINDIR)/hp-mute-leds
	install -Dm644 hp-mute-leds.8 $(DESTDIR)$(MANDIR)/man8/hp-mute-leds.8
	install -d $(DESTDIR)$(SVDIR)/hp-mute-leds/log
	sed 's|@BINDIR@|$(BINDIR)|' sv/run > $(DESTDIR)$(SVDIR)/hp-mute-leds/run
	install -m755 sv/log/run $(DESTDIR)$(SVDIR)/hp-mute-leds/log/run
	chmod 755 $(DESTDIR)$(SVDIR)/hp-mute-leds/run
	ln -sfn /run/runit/supervise.hp-mute-leds $(DESTDIR)$(SVDIR)/hp-mute-leds/supervise
	ln -sfn /run/runit/supervise.hp-mute-leds-log $(DESTDIR)$(SVDIR)/hp-mute-leds/log/supervise

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/hp-mute-leds $(DESTDIR)$(MANDIR)/man8/hp-mute-leds.8
	rm -rf $(DESTDIR)$(SVDIR)/hp-mute-leds

clean:
	rm -f hp-mute-leds $(OBJ)

.PHONY: all install uninstall clean
