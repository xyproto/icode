package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"slices"
	"strings"

	"github.com/xyproto/icode"
)

const usage = `Usage: icode2json [SENTENCE...]
       icode2json --list NAME

Decodes an ICODE, an installation code made of sentences about hats, and
prints the settings as JSON. The sentences are read from standard input
when no arguments are given.

  --list NAME   print a registry: %s
  --version     print the ICODE version

Exit status: 0 for a valid code, 1 for words that do not fit, 2 for a code
that is not complete or does not match yet.
`

func main() {
	args := os.Args[1:]
	names := make([]string, 0, len(icode.Registries))
	for name := range icode.Registries {
		names = append(names, name)
	}
	slices.Sort(names)
	if len(args) > 0 {
		switch args[0] {
		case "-h", "--help":
			fmt.Printf(usage, strings.Join(names, ", "))
			return
		case "--version":
			fmt.Println(icode.Version)
			return
		case "--list":
			r, ok := icode.Registry(nil), false
			if len(args) == 2 {
				r, ok = icode.Registries[args[1]]
			}
			if !ok {
				fmt.Fprintf(os.Stderr, "icode2json: --list needs one of: %s\n", strings.Join(names, ", "))
				os.Exit(1)
			}
			for _, e := range r {
				fmt.Printf("%s\t%s\n", e.Code, e.Name)
			}
			return
		}
	}
	var text string
	if len(args) > 0 {
		text = strings.Join(args, " ")
	} else {
		data, err := io.ReadAll(os.Stdin)
		if err != nil {
			fmt.Fprintf(os.Stderr, "icode2json: %v\n", err)
			os.Exit(1)
		}
		text = string(data)
	}
	s, warnings, err := icode.Decode(text)
	if err != nil {
		fmt.Fprintf(os.Stderr, "icode2json: %v\n", err)
		var e *icode.Error
		if errors.As(err, &e) && e.Incomplete {
			os.Exit(2)
		}
		os.Exit(1)
	}
	for _, w := range warnings {
		fmt.Fprintf(os.Stderr, "icode2json: %s\n", w)
	}
	enc := json.NewEncoder(os.Stdout)
	enc.SetEscapeHTML(false)
	enc.SetIndent("", "  ")
	if err := enc.Encode(s); err != nil {
		fmt.Fprintf(os.Stderr, "icode2json: %v\n", err)
		os.Exit(1)
	}
}
