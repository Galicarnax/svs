VERSION = 0.1.1

CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra

PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
MANDIR ?= $(PREFIX)/share/man

# `make SAN=1` builds an instrumented binary in its own directory.
ifdef SAN
BUILD = build-san
SANFLAGS = -g -fsanitize=address,undefined -fno-omit-frame-pointer
else
BUILD = build
SANFLAGS =
endif

SRC := $(wildcard src/*.c)
OBJ := $(SRC:src/%.c=$(BUILD)/%.o)
DEP := $(OBJ:.o=.d)
BIN = $(BUILD)/svs

.PHONY: all
all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) $(SANFLAGS) $(LDFLAGS) -o $@ $(OBJ) $(LDLIBS)

$(BUILD)/%.o: src/%.c Makefile | $(BUILD)
	$(CC) $(CPPFLAGS) -DVERSION='"$(VERSION)"' $(CFLAGS) $(SANFLAGS) -MMD -MP -c -o $@ $<

$(BUILD):
	mkdir -p $(BUILD)

.PHONY: check
check: $(BIN)
	SVS=$(BIN) sh tests/run.sh
	SVS=$(BIN) sh tests/runit.sh

.PHONY: install
install: $(BIN)
	install -d $(DESTDIR)$(BINDIR) $(DESTDIR)$(MANDIR)/man1
	install -m 755 $(BIN) $(DESTDIR)$(BINDIR)/svs
	install -m 644 man/svs.1 $(DESTDIR)$(MANDIR)/man1/svs.1

.PHONY: uninstall
uninstall:
	rm -f $(DESTDIR)$(BINDIR)/svs $(DESTDIR)$(MANDIR)/man1/svs.1

.PHONY: clean
clean:
	rm -rf build build-san

-include $(DEP)
