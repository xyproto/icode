VERSION = 1.0.2
PREFIX ?= /usr/local
CFLAGS ?= -O2 -Wall -Wextra -pedantic
TESTFLAGS ?= -O2 -Wall -Wextra -pedantic -Werror -D_FORTIFY_SOURCE=3
FUZZCC ?= clang
FUZZTIME ?= 60

HEADERS = icode.h icode_data.h icode_json.h

all: icode2json json2icode

icode2json json2icode: %: %.c $(HEADERS)
	$(CC) -std=c99 $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDFLAGS)

icode-test: test.c $(HEADERS)
	$(CC) -std=c99 $(CPPFLAGS) $(TESTFLAGS) -o $@ test.c $(LDFLAGS)

icode-fuzz: fuzz.c $(HEADERS)
	$(FUZZCC) -std=c99 -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all -o $@ fuzz.c

data:
	./mkdata.sh
	$(MAKE) icode2json
	./icode2json --schema >icode.schema.json

test: icode-test icode2json
	./mkdata.sh build-data.h && cmp -s build-data.h icode_data.h || { rm -f build-data.h; echo 'icode_data.h does not match the registries, run: make data' >&2; exit 1; }
	rm -f build-data.h
	./icode2json --schema | cmp -s - icode.schema.json || { echo 'icode.schema.json does not match, run: make data' >&2; exit 1; }
	./icode-test testdata/vectors.txt

fuzz: icode-fuzz
	mkdir -p build/corpus
	./icode-fuzz -max_total_time=$(FUZZTIME) -max_len=8192 -timeout=5 build/corpus

install: all
	install -Dm755 -t $(DESTDIR)$(PREFIX)/bin icode2json json2icode
	install -Dm644 -t $(DESTDIR)$(PREFIX)/include icode.h icode_data.h
	install -dm755 $(DESTDIR)$(PREFIX)/share/pkgconfig
	printf 'prefix=%s\nincludedir=$${prefix}/include\n\nName: icode\nDescription: ICODE installation codes, a C library in one header\nVersion: %s\nCflags: -I$${includedir}\n' '$(PREFIX)' '$(VERSION)' >$(DESTDIR)$(PREFIX)/share/pkgconfig/icode.pc
	install -Dm644 -t $(DESTDIR)$(PREFIX)/share/icode icode.schema.json

clean:
	rm -f icode2json json2icode icode-test icode-fuzz build-data.h
	rm -rf build

.PHONY: all data test fuzz install clean
