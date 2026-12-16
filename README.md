# ICODE

Installation code encoder and decoder.

Imagine if users could configure timezone, keyboard, wifi password etc one (1!) time, and then use this code for each new installation of Arch Linux, Debian, FreeBSD, HaikuOS and possibly even Windows!

That is the goal of this project.

The user selects their settings once, and then generates a code in the form of a sentence, like:

    Six swift copper tiaras feast in the market with three thirsty pelicans.

Decoded into JSON this becomes:

```
{
  "icode": 1,
  "timezone": "Europe/Oslo",
  "keyboard": "no",
  "locale": "nb_NO.UTF-8",
  "layout": "whole-disk",
  "filesystem": "xfs",
  "packages": [],
  "wifi": null
}
```

Then the user can remember their sentence once, or write it down, and use it forever.

This project comes with a decoder and an encoder reference application, written in Go.

The license is CC0 so that absolutely everyone can use it, with no need to give credits.

Please adopt it and make everyones lives easier, and more fun.

### General info

* Version: 1.0.0
* License: CC0
