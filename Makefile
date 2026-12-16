CC ?= cc
CFLAGS ?= -O2 -Wall -Wextra
GLIB_CFLAGS != pkg-config --cflags glib-2.0
GLIB_LIBS != pkg-config --libs glib-2.0
PREFIX ?= /usr/local

all: icode2json json2icode

icode2json json2icode: %: %.c icode.h words.txt zones.txt keyboards.txt locales.txt extras.txt
	$(CC) -std=gnu23 $(CFLAGS) $(GLIB_CFLAGS) -o $@ $< $(LDFLAGS) $(GLIB_LIBS)

install: all
	install -Dm755 -t $(DESTDIR)$(PREFIX)/bin icode2json json2icode

clean:
	rm -f icode2json json2icode

.PHONY: all install clean
