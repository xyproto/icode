package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"io"
	"os"

	"github.com/xyproto/icode"
)

const usage = `Usage: json2icode [FILE]

Makes an ICODE, an installation code made of sentences about hats, from
JSON settings as printed by icode2json. The settings come first, then one
sentence for each Wi-Fi network. The JSON is read from standard input when
no file is given, or when FILE is -.
`

func main() {
	args := os.Args[1:]
	if len(args) > 1 || (len(args) == 1 && (args[0] == "-h" || args[0] == "--help")) {
		fmt.Print(usage)
		if len(args) > 1 {
			os.Exit(1)
		}
		return
	}
	var data []byte
	var err error
	if len(args) == 1 && args[0] != "-" {
		data, err = os.ReadFile(args[0])
	} else {
		data, err = io.ReadAll(os.Stdin)
	}
	if err != nil {
		fmt.Fprintf(os.Stderr, "json2icode: %v\n", err)
		os.Exit(1)
	}
	dec := json.NewDecoder(bytes.NewReader(data))
	dec.DisallowUnknownFields()
	var s icode.Settings
	if err := dec.Decode(&s); err != nil {
		fmt.Fprintf(os.Stderr, "json2icode: %v\n", err)
		os.Exit(1)
	}
	sentences, err := icode.Encode(s)
	if err != nil {
		fmt.Fprintf(os.Stderr, "json2icode: %v\n", err)
		os.Exit(1)
	}
	for _, line := range sentences {
		fmt.Println(line)
	}
}
