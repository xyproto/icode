package icode

import (
	"encoding/json"
	"errors"
	"math/rand/v2"
	"os"
	"reflect"
	"strings"
	"testing"
)

func pick(r *rand.Rand, reg Registry) string {
	return reg[r.IntN(len(reg))].Code
}

func randomText(r *rand.Rand, min, max int, ascii bool) string {
	chars := []rune("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-_!@#$%&*+?/=,:'\"~^()[]{}<>|\\;`")
	if !ascii {
		chars = append(chars, []rune("æøåÆØÅéü☕日本")...)
	}
	for {
		n := min + r.IntN(max-min+1)
		var b strings.Builder
		for b.Len() < n {
			b.WriteRune(chars[r.IntN(len(chars))])
		}
		if s := b.String(); len(s) >= min && len(s) <= max {
			return s
		}
	}
}

func randomSettings(r *rand.Rand) Settings {
	var s Settings
	if r.IntN(4) > 0 {
		s.Timezone = pick(r, Timezones)
	}
	if r.IntN(4) > 0 {
		s.Keyboard = pick(r, Keyboards)
	}
	if r.IntN(4) > 0 {
		s.Locale = pick(r, Locales)
	}
	if r.IntN(2) == 0 {
		s.Layout = pick(r, Layouts)
	}
	if r.IntN(2) == 0 {
		s.Filesystem = pick(r, Filesystems)
	}
	for _, i := range r.Perm(len(Software))[:r.IntN(4)] {
		s.Software = append(s.Software, Software[i].Code)
	}
	if r.IntN(4) == 0 {
		s.Hostname = "host-" + strings.Repeat("x", r.IntN(10)) + "9"
	}
	if r.IntN(4) == 0 {
		s.Username = "user"
	}
	s.Encrypt = r.IntN(5) == 0
	for range r.IntN(3) {
		w := Wifi{Security: pick(r, WifiSecurity), SSID: randomText(r, 1, 32, false), Hidden: r.IntN(5) == 0}
		if w.Security != "open" {
			w.Password = randomText(r, 8, 63, true)
		}
		s.Wifi = append(s.Wifi, w)
	}
	return s
}

func canonical(s Settings) Settings {
	s.ICode = Version
	if len(s.Software) > 0 {
		var software []string
		for _, a := range Software {
			for _, b := range s.Software {
				if a.Code == b {
					software = append(software, b)
				}
			}
		}
		s.Software = software
	}
	return s
}

func TestRoundTrip(t *testing.T) {
	r := rand.New(rand.NewPCG(1, 2))
	for i := 0; i < 20000; i++ {
		s := randomSettings(r)
		sentences, err := Encode(s)
		if err != nil {
			t.Fatalf("encode %+v: %v", s, err)
		}
		got, warnings, err := Decode(strings.Join(sentences, " "))
		if err != nil || len(warnings) > 0 {
			t.Fatalf("decode %q: %v %v", sentences, err, warnings)
		}
		if want := canonical(s); !reflect.DeepEqual(got, want) {
			t.Fatalf("round trip of %q:\n got %+v\nwant %+v", sentences, got, want)
		}
	}
}

func TestOneWordChanged(t *testing.T) {
	r := rand.New(rand.NewPCG(3, 4))
	accepted, tries := 0, 0
	for i := 0; i < 3000; i++ {
		sentences, err := Encode(randomSettings(r))
		if err != nil {
			t.Fatal(err)
		}
		tokens := tokenize(sentences[0])[0]
		for j := range tokens {
			idx, _ := match(tokens)
			s := slots[j%unitWords]
			changed := append([]string(nil), tokens...)
			changed[j] = s.words[(idx[j]+1+r.IntN(len(s.words)-1))%len(s.words)]
			tries++
			if _, _, err := Decode(strings.Join(changed, " ") + "."); err == nil {
				accepted++
			}
		}
	}
	if limit := tries / 1000; accepted > limit {
		t.Fatalf("%d of %d codes with one word changed were accepted", accepted, tries)
	}
	t.Logf("%d of %d codes with one word changed were accepted", accepted, tries)
}

func TestLenient(t *testing.T) {
	s := Settings{Timezone: "Europe/Oslo", Keyboard: "no", Locale: "nb-NO",
		Wifi: []Wifi{{Security: "wpa2", SSID: "Hjemme", Password: "hemmelig123"}}}
	sentences, err := Encode(s)
	if err != nil {
		t.Fatal(err)
	}
	want := canonical(s)
	sloppy := func(text string) string {
		var out []string
		for _, w := range strings.Fields(strings.ToLower(strings.NewReplacer(".", "", ",", "").Replace(text))) {
			if fillers[w] {
				continue
			}
			if len(w) > 5 && strings.HasSuffix(w, "s") {
				w = w[:len(w)-1]
			}
			out = append(out, w)
		}
		return strings.Join(out, "\n")
	}
	for _, text := range []string{
		strings.Join(sentences, " "),
		strings.Join(sentences, "\n\n"),
		sentences[1] + " " + sentences[0],
		strings.TrimSuffix(sentences[0], ".") + " " + sentences[1],
		sloppy(sentences[0]) + " " + sloppy(sentences[1]),
		strings.ToUpper(strings.Join(sentences, " ")),
	} {
		got, _, err := Decode(text)
		if err != nil || !reflect.DeepEqual(got, want) {
			t.Errorf("decode %q: %v\n got %+v\nwant %+v", text, err, got, want)
		}
	}
}

func TestErrors(t *testing.T) {
	sentences, _ := Encode(Settings{Timezone: "UTC"})
	words := strings.Fields(strings.TrimSuffix(sentences[0], "."))
	var e *Error
	if _, _, err := Decode(strings.Join(words[:4], " ")); !errors.As(err, &e) || !e.Incomplete {
		t.Errorf("four words: %v", err)
	}
	bad := append([]string(nil), words...)
	bad[6] = "dessert"
	if _, _, err := Decode(strings.Join(bad, " ")); !errors.As(err, &e) || e.Incomplete || !strings.Contains(e.Msg, "Word 6 is a place") {
		t.Errorf("dessert: %v", err)
	}
	if _, _, err := Decode(sentences[0] + " " + sentences[0]); err == nil {
		t.Errorf("two settings sentences were accepted")
	}
	for _, s := range []Settings{
		{Timezone: "Mars/Base"},
		{Filesystem: "fat12"},
		{Software: []string{"games", "games"}},
		{Hostname: "-bad"},
		{Username: "Root"},
		{Wifi: []Wifi{{Security: "wpa2", SSID: "x", Password: "short"}}},
		{Wifi: []Wifi{{Security: "open", SSID: "x", Password: "password"}}},
		{Wifi: []Wifi{{Security: "wpa3", SSID: "", Password: "password"}}},
		{ICode: 2},
	} {
		if _, err := Encode(s); err == nil {
			t.Errorf("%+v was accepted", s)
		}
	}
}

func TestNewerFields(t *testing.T) {
	w := &bitWriter{}
	w.varint(kindSettings)
	w.varint(uint64(Timezones.Index("Europe/Oslo") + 1))
	w.varint(0)
	w.varint(0)
	f := &field{w: w}
	f.tag(fieldFilesystem, typeUint)
	w.varint(uint64(len(Filesystems) + 5))
	f.tag(40, typeString)
	w.str("from the future")
	f.tag(41, typeList)
	w.varint(2)
	w.varint(7)
	w.varint(900)
	f.tag(42, typeBits)
	w.varint(5)
	w.put(21, 5)
	f.tag(43, typeUint)
	w.varint(12345)
	future := &bitWriter{}
	future.varint(9)
	future.str("a kind of setting from the future")
	s, warnings, err := Decode(sentence(w) + " " + sentence(future))
	if err != nil {
		t.Fatal(err)
	}
	if s.Timezone != "Europe/Oslo" || s.Filesystem != "" || len(warnings) != 6 {
		t.Fatalf("got %+v with warnings %q", s, warnings)
	}
}

func TestVectors(t *testing.T) {
	data, err := os.ReadFile("testdata/vectors.json")
	if err != nil {
		t.Fatal(err)
	}
	var vectors []struct {
		Settings Settings `json:"settings"`
		ICode    []string `json:"icode"`
	}
	if err := json.Unmarshal(data, &vectors); err != nil {
		t.Fatal(err)
	}
	if len(vectors) == 0 {
		t.Fatal("no test vectors")
	}
	for _, v := range vectors {
		got, err := Encode(v.Settings)
		if err != nil || !reflect.DeepEqual(got, v.ICode) {
			t.Errorf("encode %+v: %v\n got %q\nwant %q", v.Settings, err, got, v.ICode)
		}
		s, _, err := Decode(strings.Join(v.ICode, " "))
		if err != nil || !reflect.DeepEqual(s, canonical(v.Settings)) {
			t.Errorf("decode %q: %v\n got %+v\nwant %+v", v.ICode, err, s, canonical(v.Settings))
		}
	}
}

func FuzzDecode(f *testing.F) {
	f.Add("Seventeen shiny magenta tiaras paint in the hotel with three clumsy foxes.")
	f.Fuzz(func(t *testing.T, text string) {
		s, _, err := Decode(text)
		if err != nil {
			return
		}
		sentences, err := Encode(s)
		if err != nil {
			t.Fatalf("decoded %q to %+v, which does not encode: %v", text, s, err)
		}
		again, _, err := Decode(strings.Join(sentences, " "))
		if err != nil || !reflect.DeepEqual(again, s) {
			t.Fatalf("%q decoded to %+v, then to %+v", text, s, again)
		}
	})
}
