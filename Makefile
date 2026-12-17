PREFIX ?= /usr/local
GOFLAGS ?= -trimpath -mod=readonly

all: icode2json json2icode

icode2json json2icode: $(wildcard *.go *.txt cmd/*/*.go) go.mod
	go build $(GOFLAGS) -o $@ ./cmd/$@

test:
	go test -count=1 ./...

install: all
	install -Dm755 -t $(DESTDIR)$(PREFIX)/bin icode2json json2icode
	install -Dm644 -t $(DESTDIR)$(PREFIX)/include icode.h icode_data.h
	install -Dm644 -t $(DESTDIR)$(PREFIX)/share/icode icode.schema.json

clean:
	rm -f icode2json json2icode
	rm -rf build

.PHONY: all test install clean
