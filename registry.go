package icode

import (
	"embed"
	"fmt"
	"strings"
)

//go:embed words.txt timezones.txt keyboards.txt locales.txt software.txt layouts.txt filesystems.txt wifi.txt
var files embed.FS

type Entry struct {
	Code string
	Name string
}

type Registry []Entry

func (r Registry) Index(code string) int {
	for i, e := range r {
		if e.Code == code {
			return i
		}
	}
	return -1
}

var (
	Timezones    = load("timezones.txt")
	Keyboards    = load("keyboards.txt")
	Locales      = load("locales.txt")
	Software     = load("software.txt")
	Layouts      = load("layouts.txt")
	Filesystems  = load("filesystems.txt")
	WifiSecurity = load("wifi.txt")
)

var Registries = map[string]Registry{
	"timezones":   Timezones,
	"keyboards":   Keyboards,
	"locales":     Locales,
	"software":    Software,
	"layouts":     Layouts,
	"filesystems": Filesystems,
	"wifi":        WifiSecurity,
}

func load(name string) Registry {
	data, err := files.ReadFile(name)
	if err != nil {
		panic(err)
	}
	var r Registry
	seen := map[string]bool{}
	for _, line := range strings.Split(string(data), "\n") {
		if line == "" {
			continue
		}
		code, label, _ := strings.Cut(line, "\t")
		if label == "" {
			label = code
		}
		if seen[code] {
			panic(fmt.Sprintf("%s: %q is listed twice", name, code))
		}
		seen[code] = true
		r = append(r, Entry{code, label})
	}
	return r
}
