# ICODE

Installation code encoder and decoder.

Imagine if users could configure timezone, keyboard, wifi password etc one (1!) time, and then use this code for each new installation of Arch Linux, Debian, FreeBSD, HaikuOS and possibly even Windows!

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

Each Wi-Fi network gets a sentence of its own, so the settings can be shared without sharing the Wi-Fi password:

    Sixteen fancy orange fezzes scurry in the elevator with three drowsy crocodiles, and four calm golden crowns tiptoe in the castle with three speckled horses, and eight witty orange homburgs debug in the bus.

```json
{
  "icode": 1,
  "wifi": [
    {
      "security": "wpa2",
      "ssid": "Hjemme",
      "password": "hemmelig123"
    }
  ]
}
```

Then the user can remember their sentences once, or write them down, and use them forever.

This project comes with a decoder and an encoder reference application, written in Go, and a C library for installers.

The license is CC0 so that absolutely everyone can use it, with no need to give credits.

Please adopt it and make everyones lives easier, and more fun.

## Using the tools

```sh
echo '{"timezone":"Europe/Oslo","keyboard":"no","locale":"nb-NO"}' | json2icode
icode2json Seventeen shiny magenta tiaras paint in the hotel with three clumsy foxes.
icode2json --list software
```

`icode2json` prints JSON that follows `icode.schema.json`. It reads the sentences from its arguments or from standard input. It exits with 0 for a valid code, 1 when a word does not fit, and 2 when the code is not complete or does not match yet, which is useful for checking a code while it is being typed. `json2icode` prints one sentence per line: the settings first, then one per Wi-Fi network.

Installers can run the two tools, or use the Go package `github.com/xyproto/icode` directly.

## Using the C library

`icode.h` is a C99 library in one header, with its data in `icode_data.h`. It has no dependencies beyond the C library, never allocates memory, and also builds as C++. Define `ICODE_IMPLEMENTATION` in one source file before including it:

```c
#define ICODE_IMPLEMENTATION
#include "icode.h"

icode_settings s;
char msg[256];
int rc = icode_decode("Seventeen shiny magenta tiaras paint in the hotel with three clumsy foxes.", &s, msg, sizeof msg);
if (rc == ICODE_OK)
    printf("%s %s %s\n", s.timezone, s.keyboard, s.locale);
```

* `icode_decode` returns `ICODE_OK`, `ICODE_WRONG` when a word does not fit, or `ICODE_INCOMPLETE` while the code is being typed. `msg` gets the reason, or warnings about settings that are newer than the library. Settings that are not set are `NULL` or empty.
* `icode_encode` writes the sentences to a buffer, one per line.
* `icode_registry("software", &entries)` gives the codes and English names of a registry.

`go test` checks the C library against the Go package, and `ICODE_UPDATE=1 go test` remakes `icode_data.h` and `icode.schema.json` after a registry has changed.

## Typing a code

Installers should accept codes the way people type them:

* Capital letters, punctuation and line breaks do not matter.
* The filler words `in`, `the`, `with`, `and`, `a` and `an` can be left out.
* Singular and plural both work: `tiara` or `tiaras`, `paint` or `paints`.
* The first letters of a word are enough when no other word in the same place starts with them, as long as at least three letters are typed.
* Sentences can come in any order, and a missing full stop between two sentences is fine.

When a word does not fit, say which word it is and what kind of word belongs there: “dessert” does not fit here. Word 6 is a place, like “attic”.

## Settings

`icode.schema.json` is the JSON Schema for the settings. It is made from the registries.

Every setting is optional. A setting that is left out means “ask the user, or use the default of this installer”. Installers use the settings they support, and should tell the user about the ones they cannot use.

| JSON key     | Value                                                          |
|--------------|----------------------------------------------------------------|
| `icode`      | The format version, `1`                                        |
| `timezone`   | IANA timezone, from `timezones.txt`                            |
| `keyboard`   | XKB layout, or `layout(variant)`, from `keyboards.txt`         |
| `locale`     | BCP 47 language tag, from `locales.txt`                        |
| `layout`     | How to use the disk, from `layouts.txt`                        |
| `filesystem` | Filesystem for the installed system, from `filesystems.txt`    |
| `software`   | List of kinds of software to install, from `software.txt`     |
| `hostname`   | Computer name: lowercase letters, digits and dashes            |
| `username`   | Name of the first user account                                 |
| `encrypt`    | `true` to encrypt the disk                                     |
| `wifi`       | List of networks: `security`, `ssid`, `password`, `hidden`     |

Wi-Fi `security` comes from `wifi.txt`. Open networks have no password. Other networks have a password of 8 to 63 printable ASCII characters, or 64 hex digits.

The `software` list names kinds of software, not programs or packages, so that every OS can install what fits it best. When the code asks for `pdf-reader`, Haiku, Windows, FreeBSD and Ubuntu can each pick their own PDF reader.

## The registries

The `.txt` files are the registries. Each line is a code, a tab and an English name. Codes are stored as their position in the file, so:

* **Registries are append-only.** New entries go at the end. Entries are never removed, renamed or moved.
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

| Id | Type | Setting                                          |
|----|------|--------------------------------------------------|
| 1  | 0    | `layout`, the line in `layouts.txt` counted from 0 |
| 2  | 0    | `filesystem`, counted from 0                     |
| 3  | 2    | `software`, lines counted from 0, smallest first |
| 4  | 1    | `hostname`                                       |
| 5  | 1    | `username`                                       |
| 6  | 0    | `encrypt`, 1 for true                            |

**Kind 1, a Wi-Fi network.** The fixed part is the security, counted from 0 in `wifi.txt`, then the SSID as text, then the password as text unless the network is open. Fields:

| Id | Type | Setting                |
|----|------|------------------------|
| 1  | 0    | `hidden`, 1 for true   |

### Growing the format

* New settings get new field ids.
* New values go at the end of the registries.
* Existing codes never change meaning.
* A change that cannot be made this way gets a new kind of sentence.

## Implementing ICODE

`testdata/vectors.json` has settings with the sentences they must encode to. An implementation that encodes and decodes all of them, and passes the typing rules above, can read and write codes from every other implementation.

### General info

* Version: 1.0.1
* License: CC0
