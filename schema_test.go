package icode

import (
	"bytes"
	"encoding/json"
	"os"
	"testing"
)

type obj []kv

type kv struct {
	k string
	v any
}

func (o obj) MarshalJSON() ([]byte, error) {
	var b bytes.Buffer
	b.WriteByte('{')
	for i, e := range o {
		if i > 0 {
			b.WriteByte(',')
		}
		k, _ := json.Marshal(e.k)
		v, err := json.Marshal(e.v)
		if err != nil {
			return nil, err
		}
		b.Write(k)
		b.WriteByte(':')
		b.Write(v)
	}
	b.WriteByte('}')
	return b.Bytes(), nil
}

func choices(r Registry, description string) obj {
	var one []obj
	for _, e := range r {
		if e.Name == e.Code {
			one = append(one, obj{{"const", e.Code}})
		} else {
			one = append(one, obj{{"const", e.Code}, {"title", e.Name}})
		}
	}
	return obj{{"description", description}, {"type", "string"}, {"oneOf", one}}
}

func schema() obj {
	wifi := obj{
		{"type", "object"},
		{"additionalProperties", false},
		{"required", []string{"security", "ssid"}},
		{"properties", obj{
			{"security", choices(WifiSecurity, "How the network is protected.")},
			{"ssid", obj{{"description", "The name of the network: 1 to 32 bytes of UTF-8."}, {"type", "string"}, {"minLength", 1}, {"maxLength", 32}}},
			{"password", obj{{"description", "The password: 8 to 63 printable ASCII characters, or 64 hex digits. Open networks have none."}, {"type", "string"},
				{"anyOf", []obj{{{"pattern", "^[ -~]{8,63}$"}}, {{"pattern", "^[0-9a-fA-F]{64}$"}}}}}},
			{"hidden", obj{{"description", "The network does not announce its name."}, {"type", "boolean"}}},
		}},
		{"if", obj{{"properties", obj{{"security", obj{{"const", "open"}}}}}}},
		{"then", obj{{"not", obj{{"required", []string{"password"}}}}}},
		{"else", obj{{"required", []string{"password"}}}},
	}
	return obj{
		{"$schema", "https://json-schema.org/draft/2020-12/schema"},
		{"$id", "https://raw.githubusercontent.com/xyproto/icode/main/icode.schema.json"},
		{"title", "ICODE settings"},
		{"description", "Installation settings, as decoded from an ICODE. Every setting is optional, and a setting that is left out means: ask the user, or use the default of the installer."},
		{"type", "object"},
		{"additionalProperties", false},
		{"properties", obj{
			{"icode", obj{{"description", "The ICODE format version."}, {"const", Version}}},
			{"timezone", choices(Timezones, "IANA timezone.")},
			{"keyboard", choices(Keyboards, "XKB keyboard layout, or layout(variant).")},
			{"locale", choices(Locales, "BCP 47 language tag.")},
			{"layout", choices(Layouts, "How to use the disk.")},
			{"filesystem", choices(Filesystems, "Filesystem for the installed system.")},
			{"software", obj{{"description", "Kinds of software to install. Each OS picks the programs that fit it best."}, {"type", "array"}, {"uniqueItems", true},
				{"items", choices(Software, "A kind of software.")}}},
			{"hostname", obj{{"description", "The name of the computer."}, {"type", "string"}, {"pattern", hostnameRe.String()}}},
			{"username", obj{{"description", "The name of the first user account."}, {"type", "string"}, {"pattern", usernameRe.String()}}},
			{"encrypt", obj{{"description", "Encrypt the disk."}, {"type", "boolean"}}},
			{"wifi", obj{{"description", "Wi-Fi networks to connect to. Each network is a sentence of its own."}, {"type", "array"}, {"items", wifi}}},
		}},
	}
}

func TestSchema(t *testing.T) {
	data, err := json.MarshalIndent(schema(), "", "  ")
	if err != nil {
		t.Fatal(err)
	}
	data = append(data, '\n')
	if os.Getenv("ICODE_UPDATE_SCHEMA") != "" {
		if err := os.WriteFile("icode.schema.json", data, 0o644); err != nil {
			t.Fatal(err)
		}
	}
	old, err := os.ReadFile("icode.schema.json")
	if err != nil || !bytes.Equal(old, data) {
		t.Fatal("icode.schema.json does not match the registries, run: ICODE_UPDATE_SCHEMA=1 go test -run TestSchema")
	}
}
