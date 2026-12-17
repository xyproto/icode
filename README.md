# ICODE

Installation code encoder and decoder.

Imagine if users could configure timezone, keyboard, language and user name one (1!) time, and then use this code for each new installation of Arch Linux, Debian, FreeBSD, HaikuOS and possibly even Windows!

That is the goal of this project.

The user selects their settings once, and then generates a code in the form of a sentence, like:

    Seventeen shiny magenta tiaras paint in the hotel with three clumsy foxes.

Decoded into JSON this becomes:

```json
{
  "icode": 1,
  "timezone": "Europe/Oslo",
  "keyboard": "no",
  "locale": "nb-NO"
}
```

A code only holds settings that are fine to share: no passwords and no network names. Everything else is set up after the installation.

Then the user can remember their sentence once, or write it down, and use it forever.

This project is a C library for installers, in one header, and two small programs that turn codes into JSON and back.

The license is CC0 so that absolutely everyone can use it, with no need to give credits.

Please adopt it and make everyones lives easier, and more fun.

## Building

```sh
make
make test
make install PREFIX=/usr DESTDIR="$pkgdir"
```

`make install` installs `icode2json`, `json2icode`, the headers, `icode.pc` and `icode.schema.json`. `make fuzz` runs the decoder under libFuzzer with clang, for `FUZZTIME` seconds. After a registry has changed, `make data` remakes `icode_data.h` and `icode.schema.json`, and `make test` checks that they are up to date.

## Using the tools

```sh
echo '{"timezone":"Europe/Oslo","keyboard":"no","locale":"nb-NO"}' | json2icode
icode2json Seventeen shiny magenta tiaras paint in the hotel with three clumsy foxes.
icode2json --list locales
icode2json --schema
```

`icode2json` prints JSON that follows `icode.schema.json`. It reads the sentence from its arguments or from standard input. It exits with 0 for a valid code, 1 when a word does not fit or the code is not valid, and 2 when the code is not complete or does not match yet, which is useful for checking a code while it is being typed. Warnings about settings that are newer than the program go to standard error. `json2icode` reads JSON in the same form and prints the sentence.

## Using the C library

`icode.h` is a C99 library in one header, with its data in `icode_data.h`. It has no dependencies beyond the C library, never allocates memory, and also builds as C++. `pkg-config --cflags icode` gives the include path. Define `ICODE_IMPLEMENTATION` in one source file before including it:

```c
#define ICODE_IMPLEMENTATION
#include <icode.h>

icode_settings s;
char msg[256];
int rc = icode_decode("Seventeen shiny magenta tiaras paint in the hotel with three clumsy foxes.", &s, msg, sizeof msg);
if (rc == ICODE_OK)
    printf("%s %s %s\n", s.timezone, s.keyboard, s.locale);
```

* `icode_decode` returns `ICODE_OK`, `ICODE_WRONG` when a word does not fit or the code is not valid, or `ICODE_INCOMPLETE` while the code is being typed. `msg` gets the reason, or warnings about settings that are newer than the library. Settings that are not set are `NULL`, empty or 0. `formats` is the same as `locale` when the code does not set it.
* `icode_encode` writes the sentence to a buffer.
* `icode_registry("locales", &entries)` gives the codes and English names of a registry, and `icode_os_flags("tinyhat", &entries)` the flags of an operating system: bit `n` of `osflags` is entry `n`.
* `icode_username_ok` checks a user name.

## Typing a code

Installers should accept codes the way people type them:

* Capital letters, punctuation and line breaks do not matter.
* The filler words `in`, `the`, `with`, `and`, `a` and `an` can be left out.
* Singular and plural both work: `tiara` or `tiaras`, `paint` or `paints`.
* The first letters of a word are enough when no other word in the same place starts with them, as long as at least three letters are typed.
* A missing full stop at the end is fine.

When a word does not fit, say which word it is and what kind of word belongs there: “dessert” does not fit here. Word 6 is a place, like “attic”.

## Settings

`icode.schema.json` is the JSON Schema for the settings. It is made from the registries.

Every setting is optional. A setting that is left out means “ask the user, or use the default of this installer”. Installers use the settings they support, and should tell the user about the ones they cannot use.

| JSON key      | Value                                                                  |
|---------------|------------------------------------------------------------------------|
| `icode`       | The format version, `1`                                                |
| `timezone`    | IANA timezone, from `timezones.txt`                                    |
| `keyboard`    | XKB layout, or `layout(variant)`, from `keyboards.txt`                 |
| `locale`      | Language, as a BCP 47 language tag, from `locales.txt`                 |
| `formats`     | Formats for dates, numbers and money, from `locales.txt`. The same as `locale` when left out |
| `username`    | Preferred name of the first user: `[a-z_][a-z0-9_-]{0,31}`             |
| `development` | `true` to install development tools                                    |
| `browser`     | Preferred web browser, from `browsers.txt`                             |
| `os`          | Settings for one operating system: `name` from `os.txt`, and `flags`   |

These are the settings that every installer can use. An operating system can have settings of its own in `os`: `name` says which system they are for, and `flags` lists the ones that are on, from `os-NAME.txt`. When `os` is there, the flags that are left out are off. Other systems ignore `os`.

For Tiny Hat, `os-tinyhat.txt` has `freedos`, `orbiton` and `fish`, the extra entries in its boot menu:

```json
{
  "icode": 1,
  "timezone": "Europe/Oslo",
  "keyboard": "no",
  "locale": "en-US",
  "formats": "nb-NO",
  "username": "alexander",
  "development": true,
  "browser": "firefox",
  "os": {
    "name": "tinyhat",
    "flags": ["freedos", "orbiton", "fish"]
  }
}
```

    Two grumpy gray panamas relax in the bathtub with fifteen bossy woodpeckers, and eight cheerful indigo nightcaps camp in the dungeon with eight toothy puffins, and seven quirky lime trilbies chuckle in the orchard with twelve hasty crocodiles, and fifteen merry teal toques bake.

## The registries

The `.txt` files are the registries. Each line is a code, a tab and an English name. Codes are stored as their position in the file, so:

* **Registries are append-only.** New entries go at the end. Entries are never removed, renamed or moved.
* An operating system in `os.txt` gets its flags in `os-NAME.txt`, at most 32.
* `words.txt` never changes.

## The format

### Words

`words.txt` has seven groups of words, separated by empty lines: 64 adjectives, 32 colors, 32 hats, 128 verbs, 128 places, 64 moods and 128 animals. The numbers are `two` to `seventeen`, which is 16 words. Every group size is a power of two, so each word holds a whole number of bits:

| Word | Group     | Bits | Word | Group   | Bits | Word | Group   | Bits |
|------|-----------|------|------|---------|------|------|---------|------|
| 1    | number    | 4    | 4    | hat     | 5    | 7    | number  | 4    |
| 2    | adjective | 6    | 5    | verb    | 7    | 8    | mood    | 6    |
| 3    | color     | 5    | 6    | place   | 7    | 9    | animal  | 7    |

Nine words make a part of 51 bits: `N ADJECTIVE COLOR HATS VERB in the PLACE with N MOOD ANIMALS`. A sentence is one or more parts joined with `, and `. The last part may stop after word 5 or word 6. A sentence therefore has 9k + 5, 9k + 6 or 9k + 9 words, for k = 0, 1, 2 and so on. The first letter is upper case, and the sentence ends with a full stop.

The bits of a sentence are the bits of its words in order, with the most significant bit of each word first.

### Sentence bits

The first 12 bits are the check, and the rest is the body. To make a sentence:

1. Write the payload, described below.
2. Pick the shortest sentence with room for the payload and the check, and fill the rest of the body with zero bits.
3. Pack the body into bytes, most significant bit first, with zero bits in the last byte. Compute FNV-1a 64 over these bytes. Then `check = mix(hash XOR total_bits) >> 52`, where `total_bits` is the number of bits in the whole sentence.
4. Whiten the body: XOR body bit `i` with bit `63 - i % 64` of `mix(check << 32 | i / 64)`.
5. The sentence bits are the 12 bits of `check`, followed by the whitened body.

`mix` is the splitmix64 step, with 64-bit unsigned arithmetic:

```
x += 0x9e3779b97f4a7c15
x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9
x = (x ^ (x >> 27)) * 0x94d049bb133111eb
return x ^ (x >> 31)
```

To decode, do the same in reverse, and reject the sentence when the check does not match. The whitening makes similar settings give very different sentences. It also changes every word after a mistyped word, so mistakes are caught.

### Payload

Numbers are written in groups of 4 bits, least significant group first. Each group is a continuation bit followed by 3 bits of the number. The continuation bit is 1 when another group follows. A last group of `0000` is only allowed when it is the only group.

Text is a number giving the length in bytes, followed by each byte of UTF-8:

| Bits          | Byte                                            |
|---------------|-------------------------------------------------|
| `0` + 5 bits  | `abcdefghijklmnopqrstuvwxyz .-_!@`              |
| `10` + 4 bits | `0123456789#$%&*+`                              |
| `110` + 5 bits| `ABCDEFGHIJKLMNOPQRSTUVWXYZ?/=,:'`              |
| `111` + 8 bits| Any other byte                                  |

A byte uses the first form that has it.

The payload starts with a number, the kind of sentence. After the fixed part of each kind come the optional fields. A field starts with the number `(id - previous_id) << 2 | type`, where `previous_id` starts at 0, and the ids go up. The types are:

| Type | Value                                                    |
|------|----------------------------------------------------------|
| 0    | A number                                                 |
| 1    | Text                                                     |
| 2    | A count, followed by that many numbers                   |
| 3    | A count of bits, followed by that many bits              |

The fields end where the number 0 would start, or when fewer than 4 bits are left. All bits after that must be zero. Because the type says how long each value is, a decoder skips fields it does not know, and can tell the user that the code has settings that are newer than the decoder.

**Kind 0, settings.** The fixed part is three numbers: timezone, keyboard and locale. 0 means not set, and n means line n of the registry. Fields:

| Id | Type | Setting                                                                     |
|----|------|-----------------------------------------------------------------------------|
| 1  | 0    | `formats`, the line in `locales.txt` counted from 0, left out when it is the locale |
| 2  | 1    | `username`, refused when it does not match `[a-z_][a-z0-9_-]{0,31}`        |
| 3  | 0    | `development`, 1 for true                                                   |
| 4  | 0    | `browser`, the line in `browsers.txt` counted from 0                        |
| 5  | 2    | `os`: the line in `os.txt` counted from 0, then the flags as a number where bit n is line n of `os-NAME.txt`. More numbers may follow later |

A code has one settings sentence. Sentences of other kinds are left out with a warning, so a new kind can be added later.

### Limits

* A code has at most 512 words, not counting the filler words. Longer input is refused.
* Field ids are at most 1000000.
* A text holds no zero byte.
* Decoders remember where a sentence can not start, so that trying every way to split the words takes at most about 90 000 sentence checks (512 starts, times the 171 sentence lengths up to 512 words).

### Growing the format

* New settings get new field ids.
* New values go at the end of the registries.
* Existing codes never change meaning.
* A change that cannot be made this way gets a new kind of sentence.

## Implementing ICODE

`testdata/vectors.txt` has settings with the sentences they must encode to, and codes that must be refused or give warnings, with the messages. `make test` runs them. An implementation that encodes and decodes all of them, and passes the typing rules above, can read and write codes from every other implementation.

### General info

* Version: 1.0.3
* License: CC0
